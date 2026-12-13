# Twilight OS — Roadmap

Milestone numbering starts at 0.0.1, the subject of this repository's first
engineering task. Completed items describe what is in the tree; planned items
are commitments about ordering, not about dates.

---

## 0.0.1 — Foundation audit and boot verification ✅

Delivered:

* UEFI boot media built from source in-tree (ISO 9660 + El Torito EFI image, and
  a raw FAT12 ESP), no external `xorriso`/`mkfs.fat`.
* Limine integration against the upstream protocol header, base revision 6,
  request markers preserved by the linker script.
* Kernel entry, serial console, bootloader/firmware/HHDM/memory-map/framebuffer
  validation, banner, panic path.
* Host unit tests (86 checks), ELF structure audit, three QEMU boot tests
  including a negative one, byte-identical rebuilds.
* Documentation for architecture, standards, build, boot testing and this audit.

Explicitly not delivered and not implied: interrupts, scheduling, allocators,
paging owned by the kernel, filesystems, drivers beyond one UART, user mode,
networking, graphics output, GUI, assistant subsystems.

---

## 0.0.2 — Interrupts and time

Goal: the kernel stops being a banner and starts responding.

Reconciled with the approved architecture review
(`docs/reviews/0.0.2-architecture-review.md`, frozen at revision `ff8ad9a` plus
the value-vs-address correction).

### GDT / TSS / IST

* Kernel GDT: 7 descriptors (null, kernel code/data, reserved user code/data,
  TSS low/high), fixed selectors `0x00/0x08/0x10/0x18/0x20/0x28/0x30`. Limine's
  GDT is replaced, not extended: it has no TSS slot.
* TSS with `iomap_base == sizeof(tss)` (no I/O bitmap).
* **Three IST stacks**, 8 KiB each, `aligned(16)`:
  * IST1 `g_stack_df` — vector 8 `#DF`
  * IST2 `g_stack_nmi` — vector 2 `#NMI`
  * IST3 `g_stack_mc` — vector 18 `#MC`
* The `#DF` bait stack and the frame-test scratch stack are **test builds only**
  and are compiled out of shipping builds.

### IDT and exceptions

* 256 gates, all `0x8E` interrupt gates, DPL 0. Vectors 48-255 point at a default
  handler that **panics naming the vector** — unclaimed vectors never return.
* Exception handlers with a register-dumping `panic`: all 15 GPRs, vector and
  name, error code, decoded `#PF` bits, `CR2`, `RIP`/`CS`/`RFLAGS`/`RSP`/`SS`,
  and decoded `RFLAGS` (`IF`, `IOPL`, `VM`, `RF`).
* Error-code vectors 8, 10, 11, 12, 13, 14, 17, 21, 29, 30 handled by per-vector
  stubs; all others get a synthetic zero so the frame is uniform.
* `panic` is re-entrancy safe (idempotent; second entry writes one fixed string
  with no formatting; third halts silently).

### Double-fault diagnostics — restrictions

* `#DF` runs on IST1, so its frame is on a **different stack from the one that
  failed**. `frame->rsp` is the *only* surviving record of the failing stack.
* The panic printer **must not dereference `frame->rsp`** when reporting a `#DF`:
  it prints the value, never a raw stack walk. The memory it names is, by
  definition, the memory that was exhausted or corrupted.
* `frame->rsp` holds the **interrupted `RSP` as a value**, not the address of the
  field and not necessarily 16-byte aligned. Tests compare values, never
  addresses (`&frame->rsp == frame->rsp` is false and must never be asserted).
* The frame is built at `align_down(working RSP)` per Intel SDM Vol. 3A §6.14.2,
  on IST and non-IST entries alike.

### PIC / PIT / timer

* 8259 remap to vectors 32-47 (chosen so an APIC later needs no IDT change), all
  IRQs masked until the timer is ready.
* Single EOI funnel (`irq_eoi`); no handler writes `0x20`/`0xA0` directly.
* Spurious IRQ7/IRQ15 detection via the in-service register (OCW3), including the
  asymmetric case: a spurious IRQ15 still needs a **master** EOI.
* PIT channel 0, mode 2, divisor 11932 for 100 Hz (99.9987 Hz). Frequency is
  **nominal**: this milestone has no independent time source, so no absolute-time
  claim is made or tested.
* Tick counter (`timer_ticks`), monotonic, lock-free (64-bit aligned load on
  x86-64).
* Interrupts are enabled (`sti`) only after the banner and PIC/PIT init; the idle
  loop becomes `sti; hlt` instead of 0.0.1's `cli; hlt` busy-spin.

### Testing

* **Eight QEMU boots** under `make verify`: `boot`, `boot-iso`, `boot-negative`,
  `test-exception-3`, `test-exception-0`, `test-exception-14`, `test-timer`,
  `test-double-fault`, plus `test-frame` as the assembly frame probe.
  `make test-exceptions` is an **aggregate wrapper** over the three exception
  boots — they cannot share one boot, because each ends in `panic`, which halts.
* Host unit tests grow from 86 to ~136 checks: GDT/TSS/IDT encodings, error-code
  table parity with the assembly, PIC sequence and spurious logic, EOI funnel,
  PIT divisor, tick arithmetic, stack watermark, `irq_save`/`restore`, and the
  static stub checks (push order, push count, teardown, no `sti`, no writes to
  `frame->rsp`/`frame->ss`).
* Assembly frame probe asserts **CPU-saved values** against known sentinels, with
  a deliberately unaligned original `RSP` (non-IST) and visibly distinct IST
  addresses (IST), plus full `iretq` GPR restoration.

### Exit criteria

A boot log that demonstrates, in one run each:

1. `RFLAGS.IF=1` printed, ≥ 100 ticks elapsed, zero spurious interrupts.
2. `#BP`, `#DE` and `#PF` each reported with the correct vector name, a complete
   register dump, `cr2` for `#PF`, and a clean `system halted` — across three
   separate boots.
3. `#DF` on IST1 with the interrupted `RSP` reported as a value, no triple fault,
   and the serial log complete.
4. `FRAME TEST: PASS`, covering both entry paths and `iretq` restoration.
5. `make verify` green: 8 boots, `AUDIT: PASS`, ≥ 130 host checks,
   `REPRODUCIBLE`, zero warnings.

## 0.0.3 — Physical memory manager

* Bitmap or buddy allocator over `LIMINE_MEMMAP_USABLE`, consuming the
  bootloader-reclaimable regions only after the boot information is copied out
  of them.
* Reserve the kernel image, the memory map and the framebuffer explicitly.
* `kmalloc`-style page allocator with per-page refcounts; no slab yet.
* Tests: allocator invariants on the host (allocate/free all, coalescing, double
  free detection) plus an in-guest allocation sweep whose result appears in the
  serial log.

Exit criteria: the in-guest sweep allocates and frees all usable RAM without
leaking, and the host suite covers the same code paths.

## 0.0.4 — Kernel virtual memory

* Kernel-owned page tables: keep Limine's HHDM, add a guard page below the
  kernel stack, unmap the identity map if Limine left one.
* `mmap`-style virtual range allocator for kernel-use mappings.
* NX enforcement for data pages, write-protect for rodata — making the W^X
  property the linker script establishes for segments true at page granularity.
* Tests: map/unmap/protect round-trips asserted from the guest; a deliberate
  write to a read-only page that must panic.

## 0.0.5 — Console and framebuffer

* Text console on the Limine framebuffer with a built-in bitmap font, as a
  second output device alongside the serial console, sharing the formatter.
* Scrolling, cursor, and a `dmesg`-style ring buffer so pre-console messages are
  not lost.
* Rationale for deferring it this long: 0.0.1's acceptance criteria are
  text-log-assertable, and a framebuffer path is not.

## 0.1.0 — First user space

* ELF64 loader, user address space, `syscall` entry, `write`/`exit`/`mmap`.
* A single statically linked test binary loaded from the boot media.
* SMP is explicitly out of scope until a working uniprocessor user space exists.

---

## Standing constraints for every milestone

1. Reproducible builds stay reproducible; a new dependency must justify itself
   and be pinned.
2. Zero warnings, `-Werror`, no suppression lists.
3. Every structural claim in the docs backed by an automated check.
4. No simulated kernel functionality, no placeholder subsystems that report
   success without doing work.
5. Boot tests stay automated and marker-asserted; a milestone is not done
   because someone looked at a screenshot.
6. No GUI and no assistant/agent subsystem in the kernel roadmap — neither is
   part of this project's scope.

## Known debt carried out of 0.0.1

* No dedicated static analyser in the reference environment (`cppcheck`,
  `clang-tidy`, `-fanalyzer`). `make audit` covers ELF structure only. Closing
  this requires either a tool-bearing environment or vendoring a pinned
  analyser; recorded as a limitation rather than worked around.
* No real-hardware boot has been performed. The first physical test should be a
  UEFI machine with a 1 GiB USB stick written with `build/twilight.iso`.
* The formatter has no field-width or precision support. Adequate today;
  `dmesg`-style aligned output will want it, so it is scheduled with the console
  milestone rather than bolted on.
* `tools/iso9660.py` and `tools/fat12.py` are hand-written format writers. They
  are validated by an independent parser at every build, but they are the most
  likely place for a latent bug and should stay covered by tests as they grow.
