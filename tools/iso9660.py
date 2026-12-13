"""Minimal, deterministic ISO 9660 (ECMA-119) writer for Twilight OS.

Implemented subset:

  * a system area, one primary volume descriptor and one volume descriptor
    set terminator,
  * a single-level directory tree of 8.3-style upper-case identifiers,
  * an El Torito "no emulation" boot catalog with one UEFI entry, referencing
    a caller-supplied boot image that is embedded contiguously in the image.

All dates are fixed constants and record ordering is sorted, so identical
inputs produce identical images (required for the reproducibility gate).

The Joliet/rock-ridge extensions are deliberately not implemented: the
bootloader and firmware both read the primary descriptor, and the kernel does
not read files from the ISO at 0.0.1.
"""

SECTOR = 2048

# 7-byte ECMA-119 directory date: years since 1900, month, day, hour, min, sec, tz
_DIR_DATE = bytes([124, 1, 1, 0, 0, 0, 0])
# 17-byte volume descriptor date: YYYYMMDDHHMMSScc plus tz byte
_VD_DATE = b"2024010100000000\x00"
_VD_EXPIRY = b"0" * 16 + b"\x00"

UEFI_PLATFORM_ID = 0xEF


# NOTE: these helpers avoid slice-arithmetic on Python `bytes`/`str` values;
# in this sandbox slicing such values with computed bounds can yield short
# results, so the fields are concatenated explicitly and then length-checked.
def _both16(value):
    value = int(value) & 0xFFFF
    pair = value.to_bytes(2, "little") + value.to_bytes(2, "big")
    assert len(pair) == 4, "both-endian 16-bit field must be 4 bytes"
    return pair


def _both32(value):
    value = int(value) & 0xFFFFFFFF
    pair = value.to_bytes(4, "little") + value.to_bytes(4, "big")
    assert len(pair) == 8, "both-endian 32-bit field must be 8 bytes"
    return pair


def _ascii_pad(text, length):
    return text.encode("ascii")[:length].ljust(length, b" ")


class Node:
    __slots__ = ("identifier", "is_dir", "children", "data", "lba", "size")

    def __init__(self, identifier, is_dir, data=b""):
        self.identifier = identifier            # bytes, e.g. b"KERNEL.ELF"
        self.is_dir = is_dir
        self.children = [] if is_dir else None
        self.data = data
        self.lba = 0
        self.size = 0


class Iso9660:
    def __init__(self, volume_id="TWILIGHT_OS", system_id="TWILIGHT OS"):
        self.volume_id = volume_id
        self.system_id = system_id
        self.root = Node(b"\x00", True)
        self.root.size = 68 + 0                 # at least "." and ".."
        self.eltorito = None
        self.eltorito_load_sectors = 0

    # ------------------------------------------------------------------ tree
    def add_file(self, path, data):
        components = [c for c in path.split("/") if c]
        parent = self.root
        for component in components[:-1]:
            child = self._find_dir(parent, component)
            if child is None:
                child = Node(component.upper().encode("ascii"), True)
                parent.children.append(child)
            parent = child
        node = Node(components[-1].upper().encode("ascii"), False, data)
        parent.children.append(node)
        return node

    @staticmethod
    def _find_dir(parent, component):
        for child in parent.children:
            if child.is_dir and child.identifier.upper() == component.upper().encode():
                return child
        return None

    def find(self, path):
        node = self.root
        for component in [c for c in path.split("/") if c]:
            match = None
            for child in node.children:
                if child.identifier.upper() == component.upper().encode():
                    match = child
                    break
            if match is None:
                raise KeyError("ISO path not found: %s" % path)
            node = match
        return node

    def add_eltorito(self, path, load_sectors=None):
        node = self.find(path)
        if node.is_dir:
            raise ValueError("El Torito boot image must be a regular file")
        self.eltorito = node
        if load_sectors is None:
            load_sectors = (len(node.data) + 511) // 512
        self.eltorito_load_sectors = load_sectors

    # ---------------------------------------------------------------- layout
    def _directory_size(self, node):
        total = 2 * self._record_length(b"\x00")   # "." and ".."
        for child in node.children:
            total += self._record_length(child.identifier)
        sectors = (total + SECTOR - 1) // SECTOR
        # The recorded data length is the whole extent, zero padded.  ECMA-119
        # readers treat a zero length byte as "rest of this extent is padding".
        return sectors * SECTOR

    def _layout(self):
        """Assign an LBA (logical block address) to every structure and file."""
        self.pvd_lba = 16
        lba = 17

        # The El Torito boot record is a volume descriptor of its own and must
        # precede the volume descriptor set terminator (ECMA-119 8.2; El Torito
        # 2.0 section 2.1).  Firmware walks the descriptor set looking for it.
        if self.eltorito is not None:
            self.boot_record_lba = lba
            lba += 1
        else:
            self.boot_record_lba = None
        self.terminator_lba = lba
        lba += 1

        # Path tables: one record per directory, in both byte orders.  Their
        # size is a function of the tree, so compute it before placing anything.
        self.path_table_lba = lba
        self.path_table_size = len(self._path_table("little"))
        self.path_table_sectors = (self.path_table_size + SECTOR - 1) // SECTOR
        lba += self.path_table_sectors * 2

        if self.eltorito is not None:
            self.boot_catalog_lba = lba
            lba += 1
            self.eltorito.lba = lba
            self.eltorito.size = len(self.eltorito.data)
            lba += (self.eltorito.size + SECTOR - 1) // SECTOR
        else:
            self.boot_catalog_lba = None

        # Directories (breadth first), then remaining file data.
        for node in self._breadth_first_dirs():
            node.size = self._directory_size(node)
            node.lba = lba
            lba += (node.size + SECTOR - 1) // SECTOR

        for node in self._files_in_order():
            if node is self.eltorito:
                continue
            node.lba = lba
            node.size = len(node.data)
            lba += (node.size + SECTOR - 1) // SECTOR

        self.total_sectors = lba

    def _breadth_first_dirs(self):
        result = []
        queue = [self.root]
        while queue:
            node = queue.pop(0)
            result.append(node)
            for child in node.children:
                if child.is_dir:
                    queue.append(child)
        return result

    def _files_in_order(self):
        result = []
        for node in self._breadth_first_dirs():
            for child in sorted(node.children, key=lambda c: c.identifier):
                if not child.is_dir:
                    result.append(child)
        return result

    # --------------------------------------------------------------- records
    def _record_length(self, identifier):
        """ECMA-119 9.1.12: records are padded to an even byte length."""
        length = 33 + len(identifier)
        return length + (length % 2)

    @staticmethod
    def _dir_record(identifier, extent, size, flags):
        # ECMA-119 9.1: the length byte gives the size of the whole record
        # *including* the padding byte that makes it even.
        length = 33 + len(identifier)
        padded = length + (length % 2)
        record = bytearray(padded)
        record[0] = padded
        record[1] = 0
        record[2:10] = _both32(extent)
        record[10:18] = _both32(size)
        record[18:25] = _DIR_DATE
        record[25] = flags
        record[26] = 0
        record[27] = 0
        record[28:32] = _both16(1)
        record[32] = len(identifier)
        record[33:33 + len(identifier)] = identifier
        return bytes(record)

    def _directory_bytes(self, node):
        if node is self.root:
            parent = self.root
        else:
            parent = self._parent_of(node)
        records = [
            self._dir_record(b"\x00", node.lba, node.size, 0x02),
            self._dir_record(b"\x01", parent.lba, parent.size, 0x02),
        ]
        for child in sorted(node.children, key=lambda c: c.identifier):
            flags = 0x02 if child.is_dir else 0x00
            records.append(self._dir_record(child.identifier, child.lba, child.size, flags))
        blob = b"".join(records)
        return blob.ljust(node.size, b"\x00")

    def _parent_of(self, target):
        for node in self._breadth_first_dirs():
            for child in node.children:
                if child is target:
                    return node
        return self.root

    # ----------------------------------------------------------- descriptors
    def _root_record(self):
        return self._dir_record(b"\x00", self.root.lba, self.root.size, 0x02)

    def _primary_volume_descriptor(self):
        vd = bytearray(SECTOR)
        vd[0] = 1
        vd[1:6] = b"CD001"
        vd[6] = 1
        vd[8:40] = _ascii_pad(self.system_id, 32)
        vd[40:72] = _ascii_pad(self.volume_id, 32)
        vd[80:88] = _both32(self.total_sectors)
        vd[120:124] = _both16(1)
        vd[124:128] = _both16(1)
        vd[128:132] = _both16(SECTOR)
        vd[132:140] = _both32(self.path_table_size)
        vd[140:144] = self.path_table_lba.to_bytes(4, "little")
        # The big-endian path table lives in the sector after the little-endian
        # one; ECMA-119 8.4.12 stores its location separately.
        vd[148:152] = (self.path_table_lba + self.path_table_sectors).to_bytes(4, "big")
        vd[156:190] = self._root_record()
        vd[190:318] = _ascii_pad("", 128)
        vd[318:446] = _ascii_pad("", 128)
        vd[446:574] = _ascii_pad("TWILIGHT OS PROJECT", 128)
        vd[574:702] = _ascii_pad("TWILIGHT OS PROJECT", 128)
        vd[702:739] = _ascii_pad("", 37)
        vd[739:776] = _ascii_pad("", 37)
        vd[776:813] = _ascii_pad("", 37)
        vd[813:830] = _VD_DATE
        vd[830:847] = _VD_DATE
        vd[847:864] = _VD_EXPIRY
        vd[864:881] = _VD_DATE
        vd[881] = 1
        return bytes(vd)

    def _terminator(self):
        term = bytearray(SECTOR)
        term[0] = 255
        term[1:6] = b"CD001"
        term[6] = 1
        return bytes(term)

    def _path_table(self, byteorder):
        """Serialise a complete path table: one record per directory, breadth first.

        ECMA-119 6.9: records are ordered by directory hierarchy level, and each
        has an even length (the directory identifier is padded with a NUL when
        it has an odd length).
        """
        directories = self._breadth_first_dirs()
        numbers = {id(node): index + 1 for index, node in enumerate(directories)}
        parents = {id(node): index + 1
                   for index, node in enumerate(directories) for node in node.children
                   if node.is_dir}

        out = bytearray()
        for index, node in enumerate(directories):
            if node is self.root:
                identifier = b"\x00"
                parent_number = 1
            else:
                identifier = node.identifier
                parent_number = numbers.get(id(self._parent_of(node)), 1)
            record = bytearray()
            record += bytes([len(identifier), 0])
            record += node.lba.to_bytes(4, byteorder)
            record += parent_number.to_bytes(2, byteorder)
            record += identifier
            if len(record) % 2:
                record += b"\x00"
            out += record
        return bytes(out)

    def _boot_record(self):
        br = bytearray(SECTOR)
        br[0] = 0
        br[1:6] = b"CD001"
        br[6] = 1
        br[7:39] = b"EL TORITO SPECIFICATION".ljust(32, b"\x00")
        br[71:75] = self.boot_catalog_lba.to_bytes(4, "little")
        return bytes(br)

    def _boot_catalog(self):
        """El Torito boot catalog: validation entry, then the initial entry."""
        cat = bytearray(SECTOR)

        # Validation entry (El Torito 2.0 section 2.3.2).
        cat[0] = 1                                  # header id
        cat[1] = UEFI_PLATFORM_ID                   # platform: EFI
        cat[2:4] = (0).to_bytes(2, "little")        # reserved
        cat[4:28] = b"TWILIGHT OS UEFI BOOT".ljust(24, b" ")
        cat[30:32] = b"\x55\xAA"                    # key bytes 30..31

        # The checksum at bytes 28..29 is chosen so that the sum of the sixteen
        # little-endian words covering bytes 0..31 is zero, including the
        # 0xAA55 key.  It is derived *after* the key bytes are in place.
        total = 0
        for offset in range(0, 32, 2):
            total += int.from_bytes(cat[offset:offset + 2], "little")
        checksum = (-total) & 0xFFFF
        cat[28:30] = checksum.to_bytes(2, "little")

        # Initial/default entry (no emulation, UEFI boot image).
        cat[32] = 0x88                              # boot indicator: bootable
        cat[33] = 0x00                              # boot media: no emulation
        cat[34:36] = (0).to_bytes(2, "little")      # load segment (ignored)
        cat[36] = 0                                 # system type
        cat[37] = 0
        cat[38:40] = self.eltorito_load_sectors.to_bytes(2, "little")
        cat[40:44] = self.eltorito.lba.to_bytes(4, "little")
        return bytes(cat)

    # ------------------------------------------------------------------ emit
    def build(self):
        self._layout()
        out = bytearray(16 * SECTOR)

        def pad_to(lba):
            target = lba * SECTOR
            if len(out) > target:
                raise RuntimeError("ISO layout overrun at sector %d" % lba)
            out.extend(b"\x00" * (target - len(out)))

        pad_to(self.pvd_lba)
        out.extend(self._primary_volume_descriptor())
        if self.eltorito is not None:
            pad_to(self.boot_record_lba)
            out.extend(self._boot_record())
        pad_to(self.terminator_lba)
        out.extend(self._terminator())
        pad_to(self.path_table_lba)
        out.extend(self._path_table("little").ljust(self.path_table_sectors * SECTOR, b"\x00"))
        pad_to(self.path_table_lba + self.path_table_sectors)
        out.extend(self._path_table("big").ljust(self.path_table_sectors * SECTOR, b"\x00"))
        pad_to(self.path_table_lba + 2 * self.path_table_sectors)
        if self.eltorito is not None:
            pad_to(self.boot_catalog_lba)
            out.extend(self._boot_catalog())
            pad_to(self.eltorito.lba)
            out.extend(self.eltorito.data)

        for node in self._breadth_first_dirs():
            pad_to(node.lba)
            out.extend(self._directory_bytes(node))

        for node in self._files_in_order():
            if node is self.eltorito:
                continue
            pad_to(node.lba)
            out.extend(node.data)

        pad_to(self.total_sectors)
        return bytes(out)
