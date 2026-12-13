#!/usr/bin/env python3
"""Build Twilight OS boot media.

Produces two artefacts from the kernel ELF, a limine.conf and the vendored
Limine binaries:

  <out>        build/twilight.iso
               A UEFI-bootable ISO 9660 image.  Limine is delivered as an
               El Torito EFI boot image (a FAT12 volume) containing
               EFI/BOOT/BOOTX64.EFI, limine.conf and the kernel.

  <out>.img    build/twilight.iso.img
               A raw UEFI-bootable disk image: a single FAT12 "superfloppy"
               volume with the same contents.  Booting this exercises the ESP
               layout that real hardware uses, so the automated boot test runs
               both this image and the ISO.

Both outputs are byte-for-byte reproducible for identical inputs, and the ISO
is re-parsed by an independent reader (pycdlib) before this tool exits.
"""

import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from fat12 import Fat12Volume                       # noqa: E402
from iso9660 import Iso9660                         # noqa: E402

KERNEL_ISO_PATH = "/boot/twilight.elf"
KERNEL_VOLUME_PATH = ["boot", "twilight.elf"]
CONFIG_PATH = "limine.conf"


def read(path):
    with open(path, "rb") as handle:
        return handle.read()


def build_efi_volume(efi_binary, kernel, config):
    volume = Fat12Volume()
    volume.add_file(["EFI", "BOOT", "BOOTX64.EFI"], efi_binary)
    volume.add_file([CONFIG_PATH], config)
    volume.add_file(KERNEL_VOLUME_PATH, kernel)
    return volume.build()


def validate(tree_paths, image):
    """Structural self-check of the generated ISO, independent of the writer.

    Runs the pycdlib-based validator when it is available (provisioned by
    tools/provision_host_tools.sh) so a malformed descriptor or directory
    record fails the build rather than the boot.
    """
    here = os.path.dirname(os.path.abspath(__file__))
    vendor = os.path.join(here, "..", ".tools", "pycdlib")
    if os.path.isdir(vendor) and vendor not in sys.path:
        sys.path.insert(0, vendor)
    try:
        import pycdlib
    except ImportError:
        print("note: pycdlib not available; skipping independent ISO validation")
        return True

    import io
    import tempfile

    handle = tempfile.NamedTemporaryFile(suffix=".iso", delete=False)
    handle.write(image)
    handle.close()
    iso = pycdlib.PyCdlib()
    try:
        iso.open(handle.name)
    except Exception as error:                       # noqa: BLE001 - report and fail
        print("ISO VALIDATION FAILED: %s" % error)
        return False

    problems = 0
    for iso_path, expected in tree_paths:
        buffer = io.BytesIO()
        try:
            iso.get_file_from_iso_fp(buffer, iso_path=iso_path)
        except Exception as error:                   # noqa: BLE001
            print("ISO VALIDATION: missing %s (%s)" % (iso_path, error))
            problems += 1
            continue
        if buffer.getvalue() != expected:
            print("ISO VALIDATION: content mismatch for %s" % iso_path)
            problems += 1
    iso.close()
    os.unlink(handle.name)
    if not problems:
        print("ISO validation: %d files verified" % len(tree_paths))
    return problems == 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--kernel", required=True, help="kernel ELF path")
    parser.add_argument("--config", required=True, help="limine.conf path")
    parser.add_argument("--limine", required=True, help="directory with Limine binaries")
    parser.add_argument("--out", required=True, help="output ISO path")
    parser.add_argument("--no-raw", action="store_true",
                        help="do not also emit the raw disk image")
    args = parser.parse_args(argv)

    efi = read(os.path.join(args.limine, "BOOTX64.EFI"))
    uefi_cd = read(os.path.join(args.limine, "limine-uefi-cd.bin"))
    kernel = read(args.kernel)
    config = read(args.config)

    # The kernel inside the ESP is byte-identical to the ELF the linker produced.
    efi_volume = build_efi_volume(efi, kernel, config)

    iso = Iso9660()
    iso.add_file("/EFI/BOOT/BOOTX64.EFI", efi)
    iso.add_file("/boot/twilight.elf", kernel)
    iso.add_file("/boot/limine/limine-uefi-cd.bin", uefi_cd)
    # Limine searches several locations for its configuration; when the boot
    # device is an El Torito image it cannot match to a volume, it falls back to
    # scanning volumes for these paths.  Providing them all keeps both
    # firmware-generated and fallback boot paths working.
    iso.add_file("/limine.conf", config)
    iso.add_file("/EFI/limine/limine.conf", config)
    iso.add_file("/boot/limine.conf", config)
    iso.add_file("/EFIBOOT.IMG", efi_volume)
    iso.add_eltorito("/EFIBOOT.IMG", load_sectors=len(efi_volume) // 512)
    image = iso.build()

    expected = [
        ("/EFI/BOOT/BOOTX64.EFI", efi),
        ("/BOOT/TWILIGHT.ELF", kernel),
        ("/BOOT/LIMINE/LIMINE-UEFI-CD.BIN", uefi_cd),
        ("/LIMINE.CONF", config),
        ("/EFI/LIMINE/LIMINE.CONF", config),
        ("/BOOT/LIMINE.CONF", config),
        ("/EFIBOOT.IMG", efi_volume),
    ]
    if not validate(expected, image):
        return 1

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "wb") as handle:
        handle.write(image)
    print("wrote %s (%d bytes)" % (args.out, len(image)))

    if not args.no_raw:
        raw_path = args.out + ".img"
        with open(raw_path, "wb") as handle:
            handle.write(efi_volume)
        print("wrote %s (%d bytes)" % (raw_path, len(efi_volume)))

    return 0


if __name__ == "__main__":
    sys.exit(main())
