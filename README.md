# Twilight OS

**Version 0.0.1 "First Light"** — x86-64 · UEFI · Limine boot protocol (base
revision 6).

An operating-system kernel at its first verified milestone: it boots through UEFI
via Limine, validates everything the bootloader hands it, reports the result on a
serial console, and halts cleanly — refusing to continue if the boot information
is not what the protocol promises.

This version deliberately contains **no** scheduler, interrupts, allocator,
filesystem, drivers beyond one UART, GUI or assistant subsystem. See
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) for exactly what exists and what
does not.

---

## Quick start

```sh
make              # kernel + UEFI boot media
make verify       # full acceptance gate (build, tests, audit, 3 QEMU boots,
                  # reproducibility)
```

`make verify` requires QEMU and OVMF, which this environment does not ship.
Obtain them once with:

```sh
tools/provision_host_tools.sh
```

Building the kernel and media needs only gcc, binutils, make and python3.

## Targets

```
make               build kernel + UEFI image
make kernel        build the kernel ELF only
make image         build build/twilight.iso and build/twilight.iso.img
make test          host unit tests           → 86 checks, RESULT: PASS
make audit         ELF/segment/section audit → AUDIT: PASS
make boot          boot the raw ESP in QEMU  → BOOT TEST: PASS
make boot-iso      boot the ISO in QEMU      → BOOT TEST: PASS
make boot-negative boot a rejecting kernel   → NEGATIVE BOOT TEST: PASS
make reproducible  two clean builds must hash identically
make verify        all of the above, in order
make clean | distclean | help
```

## What a successful boot looks like

```
  TWILIGHT OS 0.0.1 (First Light)
  x86-64 | UEFI | Limine boot protocol (base revision 6)
  bootloader : Limine 12.9.6
  firmware   : EFI64
  hhdm       : 0xffff800000000000
  memmap     : 36 entries, 9 usable regions
  usable RAM : 464 MiB across 9 regions (top of RAM 510 MiB)
  framebuffer: 1280x800 32 bpp (reserved for milestone 2)
  TWILIGHT OS 0.0.1: BOOT OK
```

## Documentation

| Document | Contents |
|---|---|
| [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) | boot chain, address space, Limine integration, design decisions |
| [`docs/ENGINEERING_STANDARDS.md`](docs/ENGINEERING_STANDARDS.md) | warning policy, freestanding rules, audit checks, test and reproducibility strategy |
| [`docs/BUILD.md`](docs/BUILD.md) | toolchain, host-tool provisioning, image layout, build flags, troubleshooting |
| [`docs/BOOT_TESTING.md`](docs/BOOT_TESTING.md) | QEMU harness, marker assertions, Limine caveats, limitations of the evidence |
| [`docs/ROADMAP.md`](docs/ROADMAP.md) | milestones 0.0.1 → 0.1.0 and standing constraints |
| [`docs/AUDIT-0.0.1.md`](docs/AUDIT-0.0.1.md) | the Engineering Task 001 report: results, defects found, limitations |
| [`docs/evidence/`](docs/evidence) | raw serial logs, `make verify` transcript, reproducibility hashes |

## Layout

```
kernel/src/         kernel sources (entry, boot protocol, serial, log, mm, lib)
kernel/include/     freestanding headers + vendored upstream limine.h
kernel/arch/x86_64/ linker script
tools/              image writers, QEMU harness, auditor, provisioning
tests/              host unit tests (compile the real kernel sources)
third_party/        vendored Limine 12.9.6 and OVMF
docs/               documentation and evidence
```

## Known limitations

No physical-hardware boot has been performed — all boot evidence is QEMU 11.0.2
with OVMF under TCG. No dedicated static analyser (`cppcheck`, `clang-tidy`) is
available in the reference environment; the audit covers compiler warnings and
ELF structure only. Both are recorded in
[`docs/AUDIT-0.0.1.md`](docs/AUDIT-0.0.1.md) §8.

## License

First-party code: MIT. `kernel/include/limine.h`: 0BSD (upstream).
