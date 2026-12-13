"""Deterministic FAT12 volume builder for Twilight OS boot media.

The build environment is not guaranteed to provide mtools/genimage/xorriso, so
the two FAT file systems the boot media needs are produced here in pure Python:

  * the El Torito EFI boot image embedded in the ISO (a 1.44 MiB floppy volume
    holding EFI/BOOT/BOOTX64.EFI and limine.conf), and
  * the raw UEFI-bootable disk image (build/twilight.img), which is a single
    FAT12 "superfloppy" carrying the same files.

Every byte written is a function of the input files and fixed metadata, so the
output is bit-for-bit reproducible.

Note: the ``struct`` module is intentionally not used.  Byte layout is written
out explicitly, which keeps the on-disk format visible and avoids depending on
a stdlib module that some hardened sandboxes mis-provide.
"""

SECTOR = 512
TOTAL_SECTORS = 2880                       # 1.44 MiB
RESERVED_SECTORS = 1
NUM_FATS = 2
FAT_SECTORS = 9
ROOT_ENTRIES = 224
ROOT_DIR_SECTORS = (ROOT_ENTRIES * 32) // SECTOR      # 14
DATA_START_SECTOR = RESERVED_SECTORS + NUM_FATS * FAT_SECTORS + ROOT_DIR_SECTORS  # 33
SECTORS_PER_TRACK = 18
HEADS = 2
MEDIA_DESCRIPTOR = 0xF0
END_OF_CHAIN = 0xFFF
FAT_ENTRIES = FAT_SECTORS * SECTOR * 2 // 3
VOLUME_LABEL = b"TWILIGHTOS "
VOLUME_SERIAL = 0x54574C47


def _le(value, width):
    return int(value).to_bytes(width, "little", signed=False)


class Fat12Volume:
    """An in-memory FAT12 volume with fixed geometry."""

    def __init__(self):
        self.image = bytearray(TOTAL_SECTORS * SECTOR)
        self.fat = [0] * FAT_ENTRIES
        self.fat[0] = 0xF00 | MEDIA_DESCRIPTOR
        self.fat[1] = END_OF_CHAIN
        self.next_cluster = 2
        self.root = []
        self._write_boot_sector()

    # -- boot sector --------------------------------------------------------
    def _write_boot_sector(self):
        bs = bytearray(62)
        bs[0:3] = b"\xEB\x3C\x90"                 # jmp short +0x3C ; nop
        bs[3:11] = b"TWILIGHT"                    # OEM name
        bs[11:13] = _le(SECTOR, 2)                # bytes per sector
        bs[13] = 1                                # sectors per cluster
        bs[14:16] = _le(RESERVED_SECTORS, 2)      # reserved sector count
        bs[16] = NUM_FATS
        bs[17:19] = _le(ROOT_ENTRIES, 2)
        bs[19:21] = _le(TOTAL_SECTORS, 2)
        bs[21] = MEDIA_DESCRIPTOR
        bs[22:24] = _le(FAT_SECTORS, 2)
        bs[24:26] = _le(SECTORS_PER_TRACK, 2)
        bs[26:28] = _le(HEADS, 2)
        bs[28:32] = _le(0, 4)                     # hidden sectors
        bs[32:36] = _le(0, 4)                     # total sectors (32-bit)
        bs[36] = 0x00                             # drive number
        bs[37] = 0x00                             # reserved
        bs[38] = 0x29                             # extended boot signature
        bs[39:43] = _le(VOLUME_SERIAL, 4)
        bs[43:54] = VOLUME_LABEL
        bs[54:62] = b"FAT12   "
        self.image[0:62] = bs
        # Boot code is never executed for a UEFI ESP; keep a safe halt loop.
        self.image[62:66] = b"\xFA\xF4\xEB\xFD"   # cli ; hlt ; jmp $-2
        self.image[510:512] = b"\x55\xAA"

    # -- FAT bookkeeping ----------------------------------------------------
    def _set_fat(self, index, value):
        offset = (index * 3) // 2
        current = self.fat[offset] | (self.fat[offset + 1] << 8)
        if index & 1:
            current = (current & 0x000F) | ((value & 0xFFF) << 4)
        else:
            current = (current & 0xF000) | (value & 0xFFF)
        self.fat[offset] = current & 0xFF
        self.fat[offset + 1] = (current >> 8) & 0xFF

    def _allocate(self, count):
        if count < 1:
            count = 1
        first = self.next_cluster
        if first + count > FAT_ENTRIES:
            raise RuntimeError("FAT12 volume is full")
        for i in range(count):
            self._set_fat(first + i, first + i + 1 if i < count - 1 else END_OF_CHAIN)
        self.next_cluster += count
        return first

    @staticmethod
    def _cluster_offset(cluster):
        return (DATA_START_SECTOR + (cluster - 2)) * SECTOR

    # -- directory entries --------------------------------------------------
    @staticmethod
    def _dir_entry(base, ext, attributes, cluster, size):
        """Build one 32-byte short directory entry from 8.3 components."""
        entry = bytearray(32)
        entry[0:8] = base.upper().encode("latin-1")[:8].ljust(8)
        entry[8:11] = ext.upper().encode("latin-1")[:3].ljust(3)
        entry[11] = attributes
        entry[26:28] = _le(cluster & 0xFFFF, 2)
        entry[28:32] = _le(size, 4)
        return bytes(entry)

    @classmethod
    def _entry_for(cls, name, attributes, cluster, size):
        base, ext = cls._short_parts(name)
        return cls._dir_entry(base, ext, attributes, cluster, size)

    # -- VFAT long file names ----------------------------------------------
    # The 8.3 namespace cannot represent names such as "limine.conf" (the
    # extension is four characters) or "twilight.elf", and the bootloader looks
    # files up by their real names.  Each long name is therefore preceded by
    # the standard 0x0F LFN entries that describe it, with a generated unique
    # 8.3 alias stored alongside.

    @staticmethod
    def _short_name_checksum(short_name):
        total = 0
        for byte in short_name:
            total = (((total & 1) << 7) + (total >> 1) + byte) & 0xFF
        return total

    @classmethod
    def _lfn_entries(cls, long_name, short_name):
        """Build the sequence of LFN entries (in reverse order, as stored)."""
        encoded = long_name.encode("utf-16-le")
        if len(encoded) % 2:
            raise ValueError("long name must be a whole number of UTF-16 units")
        units = [encoded[i:i + 2] for i in range(0, len(encoded), 2)]
        # Terminating NUL, then 0xFFFF padding to a 13-unit multiple.
        units.append(b"\x00\x00")
        while len(units) % 13:
            units.append(b"\xff\xff")

        count = len(units) // 13
        checksum = cls._short_name_checksum(short_name)
        entries = []
        for index in range(count):
            chunk = units[index * 13:(index + 1) * 13]
            entry = bytearray(32)
            sequence = index + 1
            entry[0] = sequence | (0x40 if index == count - 1 else 0x00)
            entry[1:11] = b"".join(chunk[0:5])
            entry[11] = 0x0F                       # LFN attribute
            entry[12] = 0
            entry[13] = checksum
            entry[14:26] = b"".join(chunk[5:11])
            entry[26:28] = (0).to_bytes(2, "little")
            entry[28:32] = b"".join(chunk[11:13])
            entries.append(bytes(entry))
        entries.reverse()                          # highest sequence first
        return entries

    @staticmethod
    def _short_parts(long_name):
        """Split a long name into its 8.3 (base, ext) components, upper-cased."""
        if long_name in (".", ".."):
            return long_name, ""                     # dot entries are verbatim
        base, dot, ext = long_name.rpartition(".")
        if not dot:                                  # no extension at all
            return long_name.upper(), ""
        return base.upper(), ext.upper()

    def _directory_blob(self, entries, cluster):
        """Serialise one directory: LFN runs followed by their short entries."""
        raw = []
        if cluster is not None:
            raw.append(self._entry_for(".", 0x10, cluster, 0))
            raw.append(self._entry_for("..", 0x10, 0, 0))

        for entry in entries:
            attributes = 0x10 if entry["dir"] else 0x20
            size = 0 if entry["dir"] else entry["size"]
            base, ext = entry["short_name"]
            short = (base.ljust(8)[:8] + ext.ljust(3)[:3]).encode("ascii")
            if self._needs_lfn(entry["long_name"]):
                raw.extend(self._lfn_entries(entry["long_name"], short))
            raw.append(self._dir_entry(base.ljust(8)[:8], ext.ljust(3)[:3],
                                       attributes, entry["cluster"], size))
        return b"".join(raw)

    def _directory_size_bytes(self, entries, cluster):
        """Exact byte size of a serialised directory, including LFN runs."""
        total = 64 if cluster is not None else 0         # "." and ".."
        for entry in entries:
            total += 32                                  # the short entry
            if self._needs_lfn(entry["long_name"]):
                units = len(entry["long_name"].encode("utf-16-le")) // 2 + 1
                total += ((units + 12) // 13) * 32       # LFN slots
        return total

    @staticmethod
    def _needs_lfn(long_name):
        """True when the name cannot be represented exactly in 8.3 form."""
        if long_name in (".", ".."):
            return False
        base, dot, ext = long_name.rpartition(".")
        if not dot:
            base, ext = long_name, ""
        if len(base) > 8 or len(ext) > 3:
            return True
        if long_name != long_name.upper():
            return True
        return False

    def _assign_directory_clusters(self, entries):
        for entry in entries:
            if not entry["dir"]:
                continue
            needed = self._directory_size_bytes(entry["entries"], 0) + 64
            sectors = max(1, (needed + SECTOR - 1) // SECTOR)
            entry["cluster"] = self._allocate(sectors)
            self._assign_directory_clusters(entry["entries"])

    def _short_name_for(self, long_name, directory):
        """Pick a unique 8.3 (base8, ext3) pair for a long name in `directory`."""
        base, ext = self._short_parts(long_name)
        used = {entry["short_name"] for entry in directory}
        candidate = (base[:8], ext[:3])
        if len(base) <= 8 and len(ext) <= 3 and candidate not in used:
            return candidate
        stem = "".join(c for c in base if c.isalnum()) or "FILE"
        for index in range(1, 100):
            suffix = "~%d" % index
            alias = (stem[:8 - len(suffix)] + suffix, ext[:3])
            if alias not in used:
                return alias
        raise RuntimeError("cannot derive a unique 8.3 name for %s" % long_name)

    # -- public API ---------------------------------------------------------
    def mkdir(self, components):
        directory = self.root
        for component in components:
            found = None
            for entry in directory:
                if entry["dir"] and entry["long_name"] == component:
                    found = entry
                    break
            if found is None:
                found = {"long_name": component, "dir": True, "entries": [],
                         "cluster": None,
                         "short_name": self._short_name_for(component, directory)}
                directory.append(found)
            directory = found["entries"]
        return directory

    def add_file(self, components, data):
        parent = self.mkdir(components[:-1])
        sectors = max(1, (len(data) + SECTOR - 1) // SECTOR)
        cluster = self._allocate(sectors)
        offset = self._cluster_offset(cluster)
        self.image[offset:offset + len(data)] = data
        name = components[-1]
        parent.append({"long_name": name, "dir": False, "cluster": cluster,
                       "size": len(data),
                       "short_name": self._short_name_for(name, parent)})

    def _write_directories(self, entries, cluster):
        blob = self._directory_blob(entries, cluster)
        if cluster is None:
            start = (RESERVED_SECTORS + NUM_FATS * FAT_SECTORS) * SECTOR
            room = ROOT_DIR_SECTORS * SECTOR
            if len(blob) > room:
                raise RuntimeError("root directory does not fit in %d entries" % ROOT_ENTRIES)
            self.image[start:start + len(blob)] = blob
        else:
            offset = self._cluster_offset(cluster)
            self.image[offset:offset + len(blob)] = blob
        for entry in entries:
            if entry["dir"]:
                self._write_directories(entry["entries"], entry["cluster"])

    def build(self):
        self._assign_directory_clusters(self.root)
        self._write_directories(self.root, None)
        fat_bytes = bytes(value & 0xFF for value in self.fat)[:FAT_SECTORS * SECTOR]
        for copy in range(NUM_FATS):
            offset = (RESERVED_SECTORS + copy * FAT_SECTORS) * SECTOR
            self.image[offset:offset + len(fat_bytes)] = fat_bytes
        return bytes(self.image)
