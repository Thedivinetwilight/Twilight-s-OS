# Twilight OS — Architecture

Version 0.0.1 ("First Light") · x86-64 · UEFI · Limine boot protocol base revision 6

This document describes **what exists in the tree today**. Anything not
implemented is called out explicitly under *Not present in 0.0.1* rather than
being described as if it worked.

---

## 1. Scope of 0.0.1

The deliverable of this version is a *verified boot*, not a usable operating
system. The kernel must be loaded by Limine through the documented UEFI path,
validate everything the bootloader hands it, report the result on a serial
console, and refuse to continue if anything is inconsistent. Every acceptance
criterion in the task was written against that one behaviour, and the code base
is deliberately sized to it:

| Component | Source files | Lines |
|---|---|---|
| Kernel entry, banner, failure path | `kernel/src/main.c` | 155 |
| Limine protocol integration | `kernel/src/boot/boot_protocol.c`, `kernel/include/boot_protocol.h` | 324 |
| Vendored protocol definitions | `kernel/include/limine.h` (upstream, unmodified) | 693 |
| Serial console (16550 UART) | `kernel/src/boot/serial.c`, `kernel/include/serial.h` | 178 |
| Formatter + logging + panic | `kernel/src/log/kprintf.c`, `kernel/include/log.h` | 310 |
| Physical-memory accounting | `kernel/src/mm/memory.c`, `kernel/include/mm.h` | 114 |
| String/memory/ctype helpers | `kernel/src/lib/{string,ctype}.c` | 191 |
| Freestanding C environment | `kernel/include/{types,stdint,stdarg,string,io}.h` | 177 |

That is ~1,450 lines of first-party kernel code plus the 693-line upstream
protocol header and a 73-line linker script. The boot media tooling is another
~1,300 lines of Python (`tools/`).

### Deliberately absent

No scheduler, threads, interrupts (IDT/PIC/APIC), paging owned by the kernel,
physical or virtual allocator, filesystem, syscalls, user mode, SMP, ACPI
parsing, or device drivers beyond the one UART. The framebuffer is *reported*
in the banner and reserved for milestone 2; nothing is drawn into it yet. There
is no GUI and no assistant/agent subsystem — neither was ever in scope.

---

## 2. Boot chain

```
  OVMF (edk2-x86_64-code.fd)
      │  reads the FAT volume / El Torito EFI image
      ▼
  \EFI\BOOT\BOOTX64.EFI                     Limine 12.9.6 (vendored)
      │  parses limine.conf from the same volume
      │  loads boot():/boot/twilight.elf, builds the HHDM,
      │  installs the kernel's page tables, disables boot services
      ▼
  kmain()  at 0xffffffff80001000            this repository
      │
      ├─ serial_init(COM1)        → UART up before anything can fail
      ├─ boot_protocol_init()     → base revision, bootloader info,
      │                             firmware type, HHDM, memory map,
      │                             framebuffer
      ├─ memory_summary()         → classify + total the memory map
      ├─ print_banner()           → the boot log a test asserts on
      └─ cpu_halt_forever()       → `cli; hlt`
```

The entry point is `kmain`, named by `ENTRY(kmain)` in the linker script. Limine
calls it with a valid stack, interrupts disabled and paging already enabled, so
no assembly stub exists — there is nothing to set up that the bootloader has not
already set up. That is a deliberate simplification and it is the property that
makes 0.0.1 auditable.

---

## 3. Address-space layout

| Region | Address | Notes |
|---|---|---|
| Kernel image | `0xffffffff80000000` … | Link base = Limine's higher-half base. `.limine_requests` first, then `.text`, `.rodata`, `.data`/`.bss`, each page-aligned |
| HHDM | `0xffff800000000000` … | Bootloader-provided direct map of all physical memory (observed offset in QEMU: exactly `0xffff800000000000`) |
| Stack | bootloader-provided | Not relocated by the kernel; the kernel does not yet own a stack |

Everything below `0xffff800000000000` is treated as a **physical** address by
`phys_to_kernel()` in `boot_protocol.c`. Since base revision 3, Limine no longer
guarantees an identity map of the low 4 GiB, so a raw physical pointer handed
back by the protocol must be offset into the HHDM before it is dereferenced.
This is the single most important correctness rule in the boot path and the
reason the header comments in `boot_protocol.h` insist on the protocol
definitions coming from upstream rather than being transcribed by hand.

### ELF segment layout (audited every build)

Produced by `make audit` from the actual binary:

```
LOAD 0  RW-  0xffffffff80000000  filesz 0x180   .limine_requests
LOAD 1  R-X  0xffffffff80001000  filesz 0x139b  .text
LOAD 2  R--  0xffffffff80003000  filesz 0xaac   .rodata + .note.gnu.build-id
LOAD 3  RW-  0xffffffff80004000  filesz 0x2     .data + .bss (memsz 0xc8)
```

No segment is writable and executable at the same time. `.limine_requests` is
read-write on purpose (the bootloader writes response pointers and the base
revision tag into it) and is the first thing in the image, which is what lets
Limine find it before any relocation is applied.

---

## 4. Limine integration

### 4.1 Protocol definitions are vendored, not transcribed

`kernel/include/limine.h` is the upstream `<limine.h>` from the
`limine-bootloader/limine-protocol` repository, unmodified:

```
sha256   bd2fa78d45353725952d7f9bd1fec17e3e19e4721af95f961d4d6b9285a1ffeb
bytes    17928
```

This hash was verified against the file served by the GitHub contents API for
`limine-protocol/include/limine.h` during this audit, and the two are
byte-identical. `boot_protocol.h` deliberately does **not** re-declare protocol
structures: it forward-declares them and defines only the kernel's own derived
`boot_info_t`. Handwritten duplicates of `limine_memmap_request` and friends
were removed because they drifted from the specification.

### 4.2 Requests published

Declared in `boot_protocol.c` with `__attribute__((used, section(".limine_requests")))`
and `volatile`, bracketed by `LIMINE_REQUESTS_START_MARKER` /
`LIMINE_REQUESTS_END_MARKER` in their own sections:

| Request | Purpose in this kernel |
|---|---|
| base revision (`LIMINE_BASE_REVISION(6)`) | Negotiation. Mandatory, must be first |
| `limine_bootloader_info_request` | Banner: `Limine 12.9.6` |
| `limine_firmware_type_request` | Assert we really are under UEFI64 |
| `limine_hhdm_request` | Required to interpret returned pointers |
| `limine_memmap_request` | The memory map, and the subject of validation |
| `limine_framebuffer_request` | Reported and reserved for milestone 2 |

The linker script `KEEP()`s all three marker/request sections and places them in
one output section, so `--gc-sections` cannot delete them. `make audit` asserts
the section exists, is ≥ 256 bytes (currently `0x180`) and starts at the link
base — a regression here would otherwise show up only as a silent bootloader
rejection.

### 4.3 Validation before use

`boot_protocol_init()` returns `false` — never a partially filled structure —
when the bootloader is unacceptable. It rejects:

* a bootloader that did not clear word 3 of the base-revision tag
  (`LIMINE_BASE_REVISION_SUPPORTED`), i.e. one older than revision 6;
* a missing or empty memory-map response;
* a `NULL` entry array;
* a `NULL` or zero-length individual entry;
* a map with no `LIMINE_MEMMAP_EXECUTABLE_AND_MODULES` region, which would mean
  the bootloader is not describing the memory it loaded the kernel into.

`memory_summary()` additionally drops entries whose `base + length` wraps the
64-bit address space and refuses a map with zero usable regions. Both layers
log the specific reason before returning.

### 4.4 Failure path

Any rejection funnels into `boot_failure(reason)` → `panic("kmain", 0, …)`,
which prints file/line/reason and calls `cpu_halt_forever()`. Invalid boot
information is never acted upon. This path is exercised automatically:
`make boot-negative` builds the same sources with
`-DTWILIGHT_TEST_INVALID_BOOT_INFO`, which makes the kernel reject a good memory
map on purpose, then asserts that the serial log contains the panic and **not**
`BOOT OK`.

---

## 5. Diagnostics model

### Serial console

A single 16550A UART on COM1 at 115200 8N1 is the only output device. The
driver disables interrupts, selects the divisor latch, programs DL = 1 (115200
with a 1.8432 MHz clock), and polls LSR for TX readiness. Every wait is bounded
by `UART_SPIN_LIMIT` (100,000 polls) so a missing UART produces a clean failure
rather than a hang; `serial_init()` self-tests via the scratch register and a
loopback check.

`limine.conf` sets `serial: yes`, so the bootloader's own diagnostics land in the
same log ahead of the kernel banner. A boot log therefore starts with Limine's
handoff report and continues into the kernel:

```
[BOOT  ] Twilight OS 0.0.1 kernel entry reached
[BOOT  ] serial console online (COM1, 115200 8N1)
[ info ] Limine base revision 6 accepted by bootloader
[ info ] registered base revision: 6
[ info ] bootloader: Limine 12.9.6
[ info ] firmware type: 2
[ info ] HHDM offset: 0xffff800000000000
[ info ] memory map: 36 entries        (disk image boot)
[ info ] memmap[0..35] …
[ info ] framebuffer: 1280x800 32 bpp (RGB)
   … banner …
  TWILIGHT OS 0.0.1: BOOT OK
[BOOT  ] entering idle loop; interrupts remain disabled
```

### Formatter

`kprintf` in `kernel/src/log/kprintf.c` is an in-tree bounded formatter
(`%s %c %d %i %u %x %X %p %%`, `z`/`ll`/`l` length modifiers). It is used instead
of a printf from a C library because there is no C library, and because the
formatter is testable on the host. Unsupported conversions print `%` followed by
the offending character rather than silently consuming an argument. Output is
written straight to the UART — there is no ring buffer, since interrupts are
disabled for the entire lifetime of the kernel at 0.0.1.

`kprintf_v` exposes the same formatter to a caller that already has a
`va_list`; it exists so the host unit tests can drive real formatting without
linking a second printf.

---

## 6. Freestanding C environment

Built with `-ffreestanding -nostdlib -nostdinc`, so `kernel/include/` supplies
the subset of the standard library the kernel uses:

| Header | Contents |
|---|---|
| `types.h` | fixed-width and pointer-sized typedefs, `bool`, `NULL`, `TWILIGHT_*` attributes |
| `stdint.h` | include-guarded wrapper re-exporting the fixed-width types |
| `stdarg.h` | `typedef __builtin_va_list va_list` plus guarded `va_start/va_end/va_arg/va_copy` |
| `string.h` | `memcpy/memset/memmove/memcmp`, `strlen/strnlen/strcmp/strncmp` |
| `io.h` | inline `inb/outb/io_wait`, `cpu_halt_forever`, `cpu_relax` |

The `stdarg.h` guards are load-bearing: the same header is compiled in a *hosted*
build by the unit tests, and an unguarded `va_*` macro definition breaks
glibc's `<stdio.h>` (`__gnuc_va_list`). The guards let one header serve both
environments without `#ifdef` litter elsewhere.

---

## 7. Build products

| Artefact | Size | Purpose |
|---|---|---|
| `kernel/bin/twilight.elf` | 62,240 B | Freestanding kernel, 4 PT_LOAD, contains debug info |
| `build/twilight.iso` | 5,136,384 B | UEFI-bootable ISO 9660 with El Torito EFI image |
| `build/twilight.iso.img` | 1,474,560 B | FAT12 superfloppy ESP, the disk-boot path |
| `build/twilight.map` | — | Linker map for size/layout inspection |

Both boot media are built by `tools/mkimage.py` from the same kernel and config;
the ISO additionally is re-parsed by pycdlib before the build is allowed to
succeed. Details are in `BUILD.md`.

---

## 8. Architectural decisions recorded

See `docs/` — this document, `ENGINEERING_STANDARDS.md` (quality gates),
`BUILD.md` (toolchain and image layout), `BOOT_TESTING.md` (QEMU harness and
Limine caveats), `ROADMAP.md` (milestones), and `AUDIT-0.0.1.md` (this task's
report). The decisions most likely to be questioned later:

1. **No assembly entry stub.** Limine's protocol guarantees the machine state at
   `kmain`; adding a stub would add a second place for the entry contract to be
   wrong.
2. **Protocol header vendored verbatim.** Transcribing structures by hand was
   the original approach and it silently drifted; see §4.1.
3. **Own ISO 9660 / FAT12 writers.** `xorriso` and `mkfs.fat` were unavailable in
   the reference environment, and vendoring a fork of them was worse than the
   ~690 lines of well-specified on-disk-format code in `tools/`
   (`iso9660.py` 391 lines, `fat12.py` 294 lines).
4. **Serial only, no VGA/framebuffer output.** A framebuffer path would add a
   second output device whose correctness could not be asserted by a text log.
5. **Host unit tests compile the real kernel sources.** `tests/GNUmakefile`
   compiles `kernel/src/**` for the host and links a UART stub, so tests exercise
   the shipped code rather than a copy of it.
6. **A negative boot test, not just a positive one.** "Handles invalid boot
   information safely" is an acceptance criterion; asserting absence of a crash
   in a passing boot does not demonstrate it.
