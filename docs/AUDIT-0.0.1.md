# Engineering Task 001 — Foundation Audit & Boot Verification

**Project:** Twilight OS · **Version:** 0.0.1 "First Light" · **Target:** x86-64, UEFI, Limine boot protocol
**Report date:** 2026-12-13 · **Branch:** `arena/dbbda062-twilight-s-os` (branched from `f1b58fb` of `main`)

Every result below was produced by running the command shown, in the reference
environment, during this task. No result is projected, estimated, or carried
over from an earlier attempt that failed. Where a requirement could not be met
because of a tooling limitation, that is stated in §8 rather than worked around.

---

## 1. Summary

| Acceptance criterion | Result | Evidence |
|---|---|---|
| Repository builds | **PASS** | §4.1 |
| Two clean builds identical | **PASS** | §6, `make reproducible` |
| UEFI image boots in QEMU | **PASS** | §5.1 (disk), §5.2 (ISO) |
| Kernel reaches entry point | **PASS** | `[BOOT  ] … kernel entry reached` in both logs |
| Bootloader info validated | **PASS** | §3.2, plus negative test §5.3 |
| Memory map retrieved/validated | **PASS** | 36 entries, 9 usable regions, 464 MiB |
| Serial confirms initialisation | **PASS** | `serial console online (COM1, 115200 8N1)` |
| Mandatory tests pass | **PASS** | 86 checks, 0 failures (§7.1) |
| Static analysis clean | **PASS (scope-limited)** | §7.2 — no dedicated analyser available, see §8 |
| Zero warnings | **PASS** | 0 warnings across a full rebuild (§7.3) |

`make verify` — the single acceptance gate — exits **0**:

```
ISO validation: 7 files verified
86 checks, 0 failure(s)
RESULT: PASS
AUDIT: PASS
BOOT TEST: PASS
BOOT TEST: PASS
NEGATIVE BOOT TEST: PASS (invalid boot information handled safely)
REPRODUCIBLE: two clean builds produced identical artefacts
```

---

## 2. Starting state

The repository contained a single commit (`f1b58fb Initial commit`) and one
tracked file, `README.md`, whose entire content was a title line. There was no
kernel, no build system, no bootloader integration, no tests and no
documentation. Phase 1's audit therefore found nothing to regress and nothing to
preserve beyond the repository name; the risk profile was entirely "new code
with no baseline", which is why the gates in §7 were built before the feature
work was considered finished rather than after.

The reference environment had gcc 12.2.0, GNU ld 2.40, GNU Make and Python 3.11,
and **no** `nasm`, `xorriso`, `mkfs.fat`, QEMU, OVMF, `cppcheck` or `clang-tidy`,
with no package manager and no general network egress. That shaped the
architecture (see §3.1) more than any design preference did.

---

## 3. Phase 2 — Limine integration verification

### 3.1 Protocol definitions replaced with upstream

The first implementation hand-wrote the protocol structures. That was wrong and
was removed: `kernel/include/limine.h` is now the upstream header from
`limine-bootloader/limine-protocol`, **unmodified**:

```
sha256  bd2fa78d45353725952d7f9bd1fec17e3e19e4721af95f961d4d6b9285a1ffeb
bytes   17928
```

Verified byte-identical against the file returned by the GitHub contents API for
`limine-protocol/include/limine.h` during this task (`identical: True`).
`kernel/include/boot_protocol.h` no longer re-declares any protocol structure; it
forward-declares them and defines only the kernel's own `boot_info_t`.

### 3.2 Spec conformance, point by point

| Requirement | Implementation | Checked by |
|---|---|---|
| Base revision negotiated | `LIMINE_BASE_REVISION(6)`, tag word 3 tested with `LIMINE_BASE_REVISION_SUPPORTED` | host test `test_base_revision_macros`, `test_base_revision_none_is_unsupported` |
| Loaded revision readable | `LIMINE_LOADED_BASE_REVISION_VALID/_REVISION` | host test `test_loaded_base_revision`; log prints `registered base revision: 6` |
| Request start marker | `LIMINE_REQUESTS_START_MARKER` in `.limine_requests_start` | host test `test_request_markers`; audit: section present, `0x180` B, at link base |
| Request end marker | `LIMINE_REQUESTS_END_MARKER` in `.limine_requests_end` | same |
| Markers preserved by linker script | `KEEP(*(.limine_requests_start)) / KEEP(*(.limine_requests)) / KEEP(*(.limine_requests_end))` in one output section with its own `PT_LOAD` | `make audit`: `.limine_requests is the first thing in the image` |
| Memory-map request | `limine_memmap_request` (48 B) | host test `test_structure_layout`; runtime: 36 entries classified |
| Framebuffer request | `limine_framebuffer_request` (48 B) | host test `test_structure_layout`; log: `1280x800 32 bpp` |
| HHDM request | `limine_hhdm_request` (48 B) | host test; log: `0xffff800000000000` |
| Entry convention | `ENTRY(kmain)`, plain C function, no assembly stub; Limine provides stack, paging, interrupts off | audit entry `0xffffffff80001000` inside `R-X` segment; both boots reach it |
| Struct layout | `sizeof`/`offsetof` asserted for request and response structs | host tests see 48/24 B and documented offsets |

One host test caught a real misunderstanding during development: a request
struct was expected to be 40 bytes; the protocol makes it 48. The test was
corrected against the upstream header, not the other way round — the header is
authoritative and the test asserts against it.

### 3.3 Validation before use

`boot_protocol_init()` rejects a bootloader that did not clear the revision tag,
a missing/empty/NULL memory map, NULL or zero-length entries, and a map with no
executable region. `memory_summary()` additionally drops entries whose
`base + length` wraps 64 bits and rejects a map with zero usable RAM. Every
rejection logs a specific reason and takes the panic path; none returns a
partially filled structure.

Pointers returned by the protocol below `0xffff800000000000` are treated as
physical and offset into the HHDM (`phys_to_kernel()`), because base revision 3+
no longer guarantees an identity map of low memory.

---

## 4. Phase 3 — Build system and boot media

### 4.1 Build

`make` on a clean tree succeeds. Full transcript head:

```
[  cc ] /home/user/Twilight-s-OS/kernel/src/main.c
[  cc ] /home/user/Twilight-s-OS/kernel/src/boot/boot_protocol.c
[  cc ] /home/user/Twilight-s-OS/kernel/src/boot/serial.c
[  cc ] /home/user/Twilight-s-OS/kernel/src/log/kprintf.c
[  cc ] /home/user/Twilight-s-OS/kernel/src/lib/string.c
[  cc ] /home/user/Twilight-s-OS/kernel/src/mm/memory.c
[link ] /home/user/Twilight-s-OS/kernel/bin/twilight.elf
ISO validation: 7 files verified
wrote /home/user/Twilight-s-OS/build/twilight.iso (5136384 bytes)
wrote /home/user/Twilight-s-OS/build/twilight.iso.img (1474560 bytes)
```

### 4.2 Media

Because `xorriso` and `mkfs.fat` are unavailable, both containers are written by
in-tree code (`tools/iso9660.py`, 391 lines; `tools/fat12.py`, 294 lines) and
every build re-parses the ISO with pycdlib, a foreign implementation, comparing
all 7 files byte-for-byte. The tree, read back independently:

```
/             dirs=[EFI, BOOT]         files=[LIMINE.CONF, EFIBOOT.IMG]
/BOOT         dirs=[LIMINE]            files=[TWILIGHT.ELF, LIMINE.CONF]
/BOOT/LIMINE                           files=[LIMINE-UEFI-CD.BIN]
/EFI          dirs=[LIMINE, BOOT]
/EFI/BOOT                              files=[BOOTX64.EFI]
/EFI/LIMINE                            files=[LIMINE.CONF]
```

El Torito validation entry: platform `0xEF` (EFI), id `TWILIGHT OS UEFI BOOT`,
initial entry media type 0 (no emulation), sector count 2880, image LBA 22.

**Defect found and fixed by this validation:** the directory record length byte
was written as `33 + len(identifier)` instead of the padded even length required
by ECMA-119 §9.1. Every record after the third in a directory then started one
byte early; pycdlib rejected the image and Limine could not match the volume.
Fixed in `tools/iso9660.py` (`_dir_record`). Earlier investigations had twice
blamed the reader for mis-parsing both-endian fields; the both-endian field is 8
bytes and must be read as `[10:14]` LE or `[14:18]` BE, never as one 4-byte
window. That was the investigator's bug, not the writer's.

---

## 5. Phase 3 — Boot verification

All three runs used QEMU 11.0.2 with OVMF, `-M q35 -m 512M -accel tcg`, serial
captured to a file. Logs: `build/logs/boot-disk.log` (6,759 B),
`build/logs/boot-iso.log` (6,613 B), `build/logs/boot-negative.log` (3,718 B).

### 5.1 Raw ESP disk boot — `make boot`

```
$ python3 tools/run_qemu.py --disk build/twilight.iso.img --serial-log build/logs/boot-disk.log
--- boot verdict ---
BOOT TEST: PASS
```

Serial log, from Limine handoff to idle:

```
[BOOT  ] Twilight OS 0.0.1 kernel entry reached
[BOOT  ] serial console online (COM1, 115200 8N1)
[ info ] Limine base revision 6 accepted by bootloader
[ info ] registered base revision: 6
[ info ] bootloader: Limine 12.9.6
[ info ] firmware type: 2
[ info ] HHDM offset: 0xffff800000000000
[ info ] memory map: 36 entries
[ info ] memmap[0..35] …                                (full dump in the log)
[ info ] framebuffer: 1280x800 32 bpp (RGB)

==========================================================
  TWILIGHT OS 0.0.1 (First Light)
  x86-64 | UEFI | Limine boot protocol (base revision 6)
==========================================================
  bootloader : Limine 12.9.6
  firmware   : EFI64
  hhdm       : 0xffff800000000000
  memmap     : 36 entries, 9 usable regions
  usable RAM : 464 MiB across 9 regions (top of RAM 510 MiB)
  framebuffer: 1280x800 32 bpp (reserved for milestone 2)
----------------------------------------------------------
  serial console initialised
  boot information validated
  memory map retrieved
  TWILIGHT OS 0.0.1: BOOT OK
----------------------------------------------------------
[BOOT  ] entering idle loop; interrupts remain disabled
```

### 5.2 ISO / El Torito boot — `make boot-iso`

```
$ python3 tools/run_qemu.py --iso build/twilight.iso --serial-log build/logs/boot-iso.log
--- boot verdict ---
BOOT TEST: PASS
```

Identical kernel output. Guest wall time to verdict ≈ 4.1 s under TCG.

### 5.3 Negative test — `make boot-negative`

A kernel built from the same sources with `-DTWILIGHT_TEST_INVALID_BOOT_INFO`
deliberately rejects a valid memory map, so the failure path is exercised rather
than assumed:

```
[error ] self-test: rejecting bootloader memory map on purpose
[PANIC ] Twilight OS kernel panic
[PANIC ] location: kmain:0
[PANIC ] reason: boot information validation failed: self-test: boot information rejected
[PANIC ] system halted
--- boot verdict (negative test) ---
NEGATIVE BOOT TEST: PASS (invalid boot information handled safely)
```

The harness additionally asserts `BOOT OK` is **absent** in this run.

---

## 6. Phase 4 — Reproducibility

`make reproducible` (`tools/reproduce.sh`): clean, build, hash, clean, build,
compare. Result:

| Artefact | SHA-256 (both builds) |
|---|---|
| `kernel/bin/twilight.elf` | `58d4c279604fa055d9da0c86b0d68c1e58eff953a592d6e3c57187aad02479de` |
| `build/twilight.iso` | `ac87c149616366983da6d8d06b90e2df0f443e6967abc1d9902a526562e8e9b0` |
| `build/twilight.iso.img` | `a91b50a39c2d3b4728ed9d6c73d8e00b81397d9ee4e553fa2a7330140a6a2033` |

```
REPRODUCIBLE: two clean builds produced identical artefacts
```

Mechanisms: `-ffile-prefix-map=$(ROOT)=.`; `--build-id=sha1`; no clock reads in
either container writer (fixed date constants); deterministic file ordering.

**Correction to an earlier claim:** a previous attempt reported
"REPRODUCIBLE" from a run in which both builds had actually failed and a stale
`build/twilight.iso.img` was compared against itself. That result was invalid
and has been discarded; the table above is from a run where both builds exited
0 and all three artefacts were rebuilt. Toolchain for these hashes: gcc 12.2.0,
GNU ld 2.40, Python 3.11.2. Hashes are only reproducible for that toolchain.

---

## 7. Phase 4 — Quality gates

### 7.1 Unit tests — `make test`

```
86 checks, 0 failure(s)
RESULT: PASS
```

19 named tests across three suites, compiled from the **real** kernel sources
(`kprintf.c`, `memory.c`, `boot_protocol.c`, `string.c`) against a UART stub that
records output and mirrors the driver's CRLF translation:

```
test_request_ids_match_protocol      test_base_revision_macros
test_base_revision_none_is_unsupported  test_loaded_base_revision
test_request_markers                 test_structure_layout
test_null_inputs                     test_wrapping_entry_is_skipped
… (full list in build/tests output)
```

Two harness defects were found and fixed here, both of the
"test passes for the wrong reason" kind:

* counters declared `static` in the shared test header produced per-translation-unit
  copies, so failures were printed but the total said `0 checks, 0 failure(s)`
  and the suite exited **0**. They are now `extern` with one definition.
* test expectations that disagreed with the protocol header (request struct size
  40 vs 48) were corrected against upstream, not against the implementation.

### 7.2 Structural audit — `make audit`

```
AUDIT: PASS
```

```
LOAD 0  RW-  vaddr=0xffffffff80000000 filesz=0x180 memsz=0x180   .limine_requests
LOAD 1  R-X  vaddr=0xffffffff80001000 filesz=0x139b memsz=0x139b  .text
LOAD 2  R--  vaddr=0xffffffff80003000 filesz=0xaac  memsz=0xaac   .rodata + build-id
LOAD 3  RW-  vaddr=0xffffffff80004000 filesz=0x2    memsz=0xc8    .data + .bss

ET_EXEC, EM_X86_64, entry 0xffffffff80001000 (higher half, inside R-X)
sections: .text .rodata .data .bss .limine_requests present;
          .comment .eh_frame .eh_frame_hdr absent
.limine_requests: 0x180 bytes, first thing in the image
undefined symbols: 0
required symbols: kmain serial_init kprintf boot_protocol_init memory_summary panic — all defined
```

This gate found a genuine defect: `panic` and the `log_*` helpers were being
removed by `--gc-sections` because nothing in the success path referenced them,
i.e. **the shipped kernel had no failure path at all**. Fixed by routing
`boot_failure()` through `panic()` (`kernel/src/main.c`), which is also why the
negative boot test in §5.3 can produce a panic at all.

### 7.3 Warnings — `make clean && make all`

Count of lines matching `warning`: **0**. `-Werror` is enabled, so a warning
would have been a build failure; the count confirms none is being suppressed.

---

## 8. Limitations — reported, not worked around

1. **No dedicated static analyser.** `cppcheck`, `clang-tidy`, `scan-build` and
   `gcc -fanalyzer` output were not obtained: none of those tools is installed
   and the environment has no package manager or general network egress. "Static
   analysis" in this report means the full warning set (`-Wall -Wextra -Wshadow
   -Wundef -Wstrict-prototypes -Wmissing-prototypes -Wmissing-declarations -Wvla
   -Wpointer-arith -Wcast-align -Wwrite-strings -Wformat=2 -Werror`) plus the
   structural auditor in §7.2. This is a real gap against the task's intent and
   is carried into `ROADMAP.md` as debt.
2. **No physical hardware.** All boot evidence is QEMU 11.0.2 + OVMF under
   `-accel tcg`, 512 MiB, `-M q35`. TCG timing is not representative; the kernel
   nonetheless bounds every UART wait rather than assuming readiness.
3. **Bootloader provenance.** Limine 12.9.6 binaries were obtained during this
   milestone and are vendored under `third_party/limine/bin`; their hashes are
   recorded below. They were not rebuilt from source, because that needs `nasm`
   and a full cross toolchain. `limine.h` provenance *is* cryptographically
   verified against upstream (§3.1).
4. **Host tool provisioning is network-dependent.** QEMU, OVMF, the musl loader
   and pycdlib come from `tools/provision_host_tools.sh` (npm registry, PyPI,
   GitHub). Builds do not need them; boot tests and independent ISO validation
   do. If pycdlib is missing, ISO validation is skipped with a printed note
   rather than silently passing.
5. **Reproducibility is toolchain-pinned**, as stated in §6.

Vendored binary hashes (SHA-256):

```
third_party/limine/bin/BOOTX64.EFI              e486ae7abd7d5b88f98f43cfd6e8f9057ff975ecd667dfb33f1581de36e00982
third_party/limine/bin/limine-uefi-cd.bin       7c2206f72ed356c388d63e7c40364611f5972171e935a9954bde339c3494d081
third_party/limine/bin/limine-bios-cd.bin       7d6a387859cf702b43ec6fe448d803ef5941ededf780461d2c0f3eac3beb5834
third_party/limine/bin/limine-bios.sys          95eed1ce394904e26167c43bb94c2a233de5fc3b26135f865ae6d43e2cdf80d4
third_party/ovmf/edk2-x86_64-code.fd            33090cc07675baa5190d9f1e84bf5176b33bcbfa9bacac522961150cdb6dbb2a
third_party/ovmf/edk2-i386-vars.fd              5d2ac383371b408398accee7ec27c8c09ea5b74a0de0ceea6513388b15be5d1e
```

---

## 9. Modified / created files

Kernel (7 C files, 14 headers, 1 linker script):

```
kernel/src/main.c                     entry, banner, boot_failure → panic
kernel/src/boot/boot_protocol.c       requests, revision check, validation, phys→HHDM
kernel/src/boot/serial.c              16550A driver, bounded waits, loopback self-test
kernel/src/log/kprintf.c              bounded formatter, log_* , panic
kernel/src/mm/memory.c                memory-map classification and totals
kernel/src/lib/string.c               mem*/str* implementations
kernel/src/lib/ctype.c                character classification
kernel/include/limine.h               upstream protocol header, unmodified (693 lines)
kernel/include/boot_protocol.h        boot_info_t and accessors (no protocol structs)
kernel/include/{serial,mm,log,string,io,types,stdint,stdarg}.h
kernel/arch/x86_64/linker.ld          PHDRS with per-segment flags, KEEP(.limine_requests*)
```

Build and tooling:

```
Makefile                    all/kernel/image/test/audit/boot/boot-iso/boot-negative/
                            reproducible/verify/clean/distclean/help
limine.conf                 timeout 0, default_entry 1, serial mirroring, boot(): path
tools/mkimage.py            ISO + ESP assembly, pycdlib validation of 7 files
tools/iso9660.py            ISO 9660 writer incl. El Torito (record padding fix)
tools/fat12.py              FAT12 superfloppy writer
tools/run_qemu.py           QEMU+OVMF harness, positive and negative marker assertions
tools/audit.py              ELF/segment/section/symbol auditor
tools/reproduce.sh          two-clean-build hash comparison
tools/provision_host_tools.sh   QEMU/OVMF/musl/pycdlib provisioning (--check mode)
tools/GNUmakefile           audit wrapper
tests/GNUmakefile           host build of the real kernel sources
tests/test_main.c, test.h   harness and counters
tests/test_kprintf.c, test_memory.c, test_boot_protocol.c   19 tests / 86 checks
tests/support/serial_stub.{c,h}   UART capture used by the tests
docs/ARCHITECTURE.md, ENGINEERING_STANDARDS.md, BUILD.md, BOOT_TESTING.md,
docs/ROADMAP.md, docs/AUDIT-0.0.1.md
README.md                   rewritten: what 0.0.1 is, how to build and verify
```

Vendored (not authored here): `third_party/limine/**` (Limine 12.9.6),
`third_party/ovmf/**` (edk2), `kernel/include/limine.h` (limine-protocol).

---

## 10. Architectural decisions

Full rationale in `docs/ARCHITECTURE.md` §8. The ones that will be questioned:

1. **No assembly entry stub.** The protocol defines the state at `kmain`; a stub
   would be a second place for the entry contract to be wrong.
2. **Protocol header vendored verbatim** after a hand-written version drifted.
3. **Own ISO 9660 and FAT12 writers** — no `xorriso`/`mkfs.fat` available, and
   every build re-validates the output with a foreign parser.
4. **Serial only.** A framebuffer console would add an output device that a text
   log cannot assert on. Framebuffer info is reported and reserved.
5. **Host tests compile the shipped sources**, not a copy.
6. **A negative boot test**, because "handles invalid boot information safely"
   cannot be demonstrated by a successful boot.
7. **Boot tooling provisioned by script, never by the Makefile** — it touches the
   network and writes outside the tree, so it must not be an implicit build step.

---

## 11. Recommended next milestone

**0.0.2 — Interrupts and time** (`docs/ROADMAP.md`): GDT/TSS with an IST double-fault
stack, an IDT with exception handlers and a register-dumping panic, PIC remap, a
100 Hz PIT tick, and the first `sti`. This is the smallest next step that turns
the kernel from a banner into a responder, and it is the first milestone where
`-mno-red-zone` and the interrupt-safety assumptions made in 0.0.1 are actually
load-bearing. Physical memory management (0.0.3) should follow, not precede it:
an allocator is far easier to debug once faults are reported with a register dump
instead of silently halting.

Closing the static-analysis gap (§8.1) is the highest-value item that is not
kernel work; it needs an environment with `cppcheck`/`clang-tidy` or a pinned
in-tree analyser.

---

## 12. Commit

Git commit: **`47b507a799983335a145dff912b6d3e91a3b76e1`**
("Twilight OS 0.0.1: foundation audit and boot verification")
Branch: `arena/dbbda062-twilight-s-os`, branched from `f1b58fb` of `main`.

`make verify` was re-run on the committed tree and exited 0 with all gates green
(86 checks / 0 failures, `AUDIT: PASS`, two `BOOT TEST: PASS`,
`NEGATIVE BOOT TEST: PASS`, `REPRODUCIBLE`). The transcript of that run is
`docs/evidence/verify.log`, and the raw serial logs are
`docs/evidence/boot-{disk,iso,negative}.log`.
