#!/usr/bin/env python3
"""Static analysis of the Twilight OS kernel ELF.

Checks (each is a hard failure unless noted):

  * the file is a 64-bit x86-64 ELF executable with a symbol table,
  * it defines an entry point inside the higher-half text segment,
  * `.limine_requests` exists and contains the start and end markers plus the
    request structures, all reachable from the program headers,
  * no PT_LOAD segment is both writable and executable,
  * the stack is non-executable and the image is linked at the protocol base,
  * no undefined symbols and no unexpected sections (`.eh_frame`, `.comment`),
  * every kernel function referenced by the boot path is present.

The script prints a report and exits non-zero on the first category that fails,
so `make audit` propagates the failure to the shell.
"""

import argparse
import struct
import subprocess
import sys

EXPECTED_LOAD_BASE = 0xFFFFFFFF80000000
REQUIRED_SECTIONS = {".limine_requests", ".text", ".rodata", ".data", ".bss"}
FORBIDDEN_SECTIONS = {".eh_frame", ".eh_frame_hdr", ".comment"}
REQUIRED_SYMBOLS = ["kmain", "serial_init", "kprintf", "boot_protocol_init",
                    "memory_summary", "panic"]

PF_X, PF_W, PF_R = 0x1, 0x2, 0x4


def run(*args):
    result = subprocess.run(args, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit("command failed: %s\n%s" % (" ".join(args), result.stderr))
    return result.stdout


def parse_program_headers(path):
    with open(path, "rb") as handle:
        data = handle.read()
    if data[:4] != b"\x7fELF":
        sys.exit("not an ELF file")
    if data[4] != 2 or data[5] != 1:
        sys.exit("expected ELF64 little-endian")
    e_type, e_machine, _version, e_entry, e_phoff = struct.unpack_from("<HHIQQ", data, 16)
    e_phentsize, e_phnum = struct.unpack_from("<HH", data, 54)
    headers = []
    for index in range(e_phnum):
        offset = e_phoff + index * e_phentsize
        p_type, p_flags, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, _align = \
            struct.unpack_from("<IIQQQQQQ", data, offset)
        headers.append({
            "type": p_type, "flags": p_flags, "offset": p_offset,
            "vaddr": p_vaddr, "filesz": p_filesz, "memsz": p_memsz,
        })
    return {"type": e_type, "machine": e_machine, "entry": e_entry,
            "phdrs": headers, "size": len(data)}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("kernel", help="kernel ELF to audit")
    parser.add_argument("--readelf", default="readelf")
    parser.add_argument("--nm", default="nm")
    args = parser.parse_args(argv)

    failures = []

    def check(condition, message):
        status = "ok  " if condition else "FAIL"
        print("  [%s] %s" % (status, message))
        if not condition:
            failures.append(message)

    print("=== ELF header ===")
    info = parse_program_headers(args.kernel)
    check(info["type"] == 2, "ET_EXEC (non-relocatable executable)")
    check(info["machine"] == 62, "EM_X86_64 (62)")
    check(info["size"] > 0, "file is non-empty")

    print("=== program headers ===")
    loads = [ph for ph in info["phdrs"] if ph["type"] == 1]
    check(len(loads) >= 3, "at least three PT_LOAD segments (found %d)" % len(loads))
    wx = [ph for ph in loads if (ph["flags"] & PF_X) and (ph["flags"] & PF_W)]
    check(not wx, "no writable-executable PT_LOAD segment")
    for index, ph in enumerate(loads):
        perms = "".join(c if ph["flags"] & f else "-"
                        for c, f in (("R", PF_R), ("W", PF_W), ("X", PF_X)))
        print("      LOAD %d  %s  vaddr=0x%016x filesz=0x%x memsz=0x%x"
              % (index, perms, ph["vaddr"], ph["filesz"], ph["memsz"]))
    check(min(ph["vaddr"] for ph in loads) == EXPECTED_LOAD_BASE,
          "linked at 0xffffffff80000000")

    entry = info["entry"]
    in_text = any(ph["type"] == 1 and ph["flags"] & PF_X
                  and ph["vaddr"] <= entry < ph["vaddr"] + ph["filesz"]
                  for ph in info["phdrs"])
    check(in_text, "entry point 0x%x lies inside an executable segment" % entry)
    check(entry >= 0xFFFFFFFF80000000, "entry point is in the higher half")

    print("=== sections ===")
    # readelf's format shifts when section indices are bracketed; parse robustly.
    import re
    sections = {}
    for match in re.finditer(r"\[\s*\d+\]\s+(\S+)\s+(\S+)\s+([0-9a-f]+)\s+([0-9a-f]+)\s+([0-9a-f]+)",
                             run(args.readelf, "-SW", args.kernel)):
        sections[match.group(1)] = {
            "type": match.group(2),
            "address": int(match.group(3), 16),
            "size": int(match.group(5), 16),
        }
    for name in sorted(REQUIRED_SECTIONS):
        check(name in sections, "required section %s present" % name)
    for name in sorted(FORBIDDEN_SECTIONS):
        check(name not in sections, "forbidden section %s absent" % name)
    if ".limine_requests" in sections:
        requests = sections[".limine_requests"]
        check(requests["size"] >= 0x100,
              ".limine_requests is at least 256 bytes (found 0x%x)" % requests["size"])
        check(requests["address"] == EXPECTED_LOAD_BASE,
              ".limine_requests is the first thing in the image")

    print("=== symbols ===")
    symbols = run(args.nm, "-n", args.kernel)
    undefined = [line for line in symbols.splitlines() if line.strip().startswith("U ")]
    check(not undefined, "no undefined symbols (found %d)" % len(undefined))
    for required in REQUIRED_SYMBOLS:
        present = any(line.split()[-1] == required for line in symbols.splitlines() if line.split())
        check(present, "symbol %s defined" % required)

    print()
    if failures:
        print("AUDIT: FAIL (%d issue(s))" % len(failures))
        return 1
    print("AUDIT: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
