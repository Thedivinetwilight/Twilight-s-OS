# Twilight OS — Engineering Standards

Version 0.0.1. These are the rules the tree is actually held to, and each one
names the mechanism that enforces it. A rule with no enforcement mechanism is
called out as such rather than listed as if it were automatic.

---

## 1. Zero-warning policy

The kernel is compiled with an explicit warning set and `-Werror`:

```
-Wall -Wextra -Wshadow -Wundef -Wstrict-prototypes -Wmissing-prototypes
-Wmissing-declarations -Wvla -Wpointer-arith -Wcast-align -Wwrite-strings
-Wformat=2 -Werror
```

A warning is a build failure; there is no suppression list and no
`-Wno-*` anywhere in the tree. `make all` on a clean tree produces **0 lines
matching "warning"** (verified during the audit, see `AUDIT-0.0.1.md`).

The host test build uses the same warning set minus the freestanding-only
flags, so test code cannot be sloppier than kernel code.

Two things this policy forced early, worth remembering:

* `-Wformat=2` rejects a format literal that is deliberately invalid. Tests
  that exercise the "unknown conversion" path pass the format through a
  variable and add an explicit argument, so `-Wformat-security` stays happy.
* `-Wmissing-prototypes` requires `kmain` to have a visible declaration even
  though the linker script is what makes it the entry point. It is declared
  above its definition in `main.c`.

## 2. Freestanding discipline

Every kernel translation unit is compiled with:

```
-ffreestanding -nostdinc -fno-builtin -fno-common -fno-strict-aliasing
-fno-stack-protector -fno-asynchronous-unwind-tables -fno-unwind-tables
-fno-pic -fno-pie -fcf-protection=none -fno-stack-clash-protection
-ffunction-sections -fdata-sections -m64 -march=x86-64
-mno-80387 -mno-mmx -mno-sse -mno-sse2 -mno-red-zone -mcmodel=kernel -O2 -g
-nostdinc -I kernel/include
```

Each flag is load-bearing and is documented in the `Makefile` beside it. The
short version: no libc exists at the kernel's address, the bootloader does not
save FPU/SSE state, and the red zone would be clobbered the moment an interrupt
handler exists. `-nostdinc` means any accidental `#include <stdio.h>` fails at
compile time rather than at link time.

There are no undefined symbols in the final ELF — `make audit` asserts this on
every build.

## 3. Structural auditing

`tools/audit.py` (invoked by `make audit`) parses the ELF and fails the build
on any of:

| Check | Current value |
|---|---|
| `ET_EXEC`, `EM_X86_64` | pass |
| ≥ 3 `PT_LOAD` segments | 4 |
| No segment both writable and executable | none |
| Linked at `0xffffffff80000000` | pass |
| Entry point inside an executable segment, in the higher half | `0xffffffff80001000` |
| Required sections present | `.text .rodata .data .bss .limine_requests` |
| Forbidden sections absent | `.eh_frame .eh_frame_hdr .comment` |
| `.limine_requests` ≥ 256 bytes | `0x180` |
| `.limine_requests` is first in the image | pass |
| No undefined symbols | 0 |
| Required symbols defined | `kmain serial_init kprintf boot_protocol_init memory_summary panic` |

The symbol list is not boilerplate. `panic` was initially absent from the
binary: it and the `log_*` helpers were unreachable and `--gc-sections`
removed them, which meant the *failure path did not exist in the shipped
kernel*. The audit caught it, and the fix was to wire `panic` into
`boot_failure()` rather than to relax the check.

**Honest limitation:** no dedicated static analyser (`cppcheck`, `clang-tidy`,
`-fanalyzer`, `scan-build`) is installed in the reference environment and none
could be obtained — the sandbox has no package manager or general network
egress. "Static analysis" in this project therefore means the warning set above
plus the structural auditor above. This is reported as a gap, not glossed over;
see `AUDIT-0.0.1.md` §Limitations.

## 4. Testing

### 4.1 Host unit tests — `make test`

`tests/GNUmakefile` compiles the **real** kernel sources (`kprintf.c`,
`memory.c`, `boot_protocol.c`, `string.c`) for the host with
`-DTWILIGHT_UNIT_TESTS`, and links them against `tests/support/serial_stub.c`,
which captures UART output into an 8 KiB buffer with the same CRLF translation
as the real driver. Hardware access is replaced through a seam, not by
modifying the code under test.

Current result: **86 checks, 0 failures, 19 named tests, RESULT: PASS.**

Coverage by suite:

* `test_kprintf.c` — text output, `%s %c %d %u %x %X %p %%`, `INT64_MIN`/
  `INT64_MAX`, pointer formatting, mixed arguments, unknown conversion
  handling, `\n` → CRLF translation.
* `test_memory.c` — type-name mapping for every `LIMINE_MEMMAP_*` value,
  totals, exclusion of framebuffer/MMIO from `highest_usable_end`, rejection of
  a map with no usable RAM, `NULL` arguments, 64-bit wrapping entries dropped.
* `test_boot_protocol.c` — request IDs against the protocol constants,
  `LIMINE_BASE_REVISION`/`_SUPPORTED` semantics (including the "old
  bootloader leaves word 3 set" case), loaded-revision macros, request
  start/end markers, struct sizes and offsets (`limine_memmap_request` = 48 B,
  `limine_memmap_response` = 24 B, HHDM request 48 B, framebuffer request 48 B).

### 4.2 Boot tests — `make boot`, `make boot-iso`, `make boot-negative`

A boot is a test with an assertion, not a manual observation. `run_qemu.py`
exits non-zero unless the serial log contains every required marker and none of
the forbidden ones.

| Target | Path exercised | Required markers |
|---|---|---|
| `make boot` | FAT12 ESP as a raw disk (`-drive if=ide`) | `TWILIGHT OS 0.0.1`, `kernel entry reached`, `serial console online`, `memory map`, `BOOT OK` |
| `make boot-iso` | ISO 9660 with El Torito EFI image (`-cdrom`) | same |
| `make boot-negative` | same media, kernel built with `-DTWILIGHT_TEST_INVALID_BOOT_INFO` | `PANIC`, `boot information validation failed`, `system halted`; and **not** `BOOT OK` |

`BOOT FAILED`, `PANIC` and `No bootable device` are forbidden in the two positive
tests, so a kernel that panics mid-way can never be scored as a success.

### 4.3 What is *not* tested

Nothing asserts interrupt behaviour, SMP, paging beyond what Limine installed,
or anything on real hardware. All boot evidence comes from QEMU+OVMF; there is
no physical-machine test in this milestone and none is claimed.

## 5. Reproducibility

Requirement: two clean builds produce byte-identical artefacts.

Mechanism: `-ffile-prefix-map=$(ROOT)=.` strips absolute build paths from the
objects; the linker uses `--build-id=sha1` (a content hash, not a timestamp);
and neither `iso9660.py` nor `fat12.py` reads the clock — every timestamp field
they write is the fixed constant declared beside it. File ordering inside both
containers comes from explicit `add_file()` calls in `mkimage.py`, so it does
not depend on filesystem or dictionary iteration order.

Verification (performed during the audit — full log in `AUDIT-0.0.1.md`):

```
make clean && make all      # build 1
sha256sum kernel/bin/twilight.elf build/twilight.iso build/twilight.iso.img
make clean && make all      # build 2
sha256sum …                 # identical
```

Coverage caveat: the kernel embeds DWARF debug info that references source
paths, and those are already normalised by `-ffile-prefix-map`, so the `.elf`
hashes match as well. Reproducibility is only claimed for the same compiler,
linker and Python versions — the versions used are recorded in
`AUDIT-0.0.1.md`.

## 6. Generated artefacts are validated, not trusted

The ISO is written by this repository's own code, so it is re-read by a foreign
implementation before the build succeeds. `tools/mkimage.py` loads pycdlib from
`.tools/` (when provisioned) and compares **every** file in the image
byte-for-byte against its input. The current build reports:

```
ISO validation: 7 files verified
```

If pycdlib is absent the validator prints a note and is skipped — it does not
silently pass. The independent parser is what caught the real defect in this
milestone: directory record length bytes must be the *padded* (even) length per
ECMA-119 §9.1, and the writer had emitted the unpadded length.

## 7. Failure paths

* Every boot-validation failure calls `panic()`, which prints reason and halts.
  `panic` is `_Noreturn` and its absence from the binary is an audit failure.
* `-Werror` plus `-Wmissing-prototypes` means a new function without a
  declaration fails the build.
* Recursive make error propagation is used deliberately: `make verify` stops at
  the first failing gate, and each gate exits non-zero on failure.
* No test result in any document is written from memory; every number quoted in
  `docs/` was copied from a command output produced in this milestone.

## 8. Code conventions

* One public header per module under `kernel/include/`, one source tree under
  `kernel/src/<subsystem>/`.
* SPDX identifier at the top of every source file (`MIT` for first-party code,
  `0BSD` for the vendored `limine.h`).
* `snake_case` for functions and variables, `_t` suffix for typedefs,
  `g_` prefix for file-scope mutable state, `TWILIGHT_` prefix for macros that
  leave a header.
* Attributes come from `types.h` (`TWILIGHT_NODISCARD`, `TWILIGHT_PRINTF`,
  `TWILIGHT_NORETURN`), never spelled inline in kernel headers.
* Comments explain *why*, and where a constant comes from a specification the
  clause is cited (ECMA-119, Intel SDM, Limine protocol revision).
* No `printk`-style variadic macro trickery; `PANIC(...)` is the only macro that
  forwards varargs and it exists solely to capture `__FILE__`/`__LINE__`.
