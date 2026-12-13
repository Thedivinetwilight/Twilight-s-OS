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

* GDT + TSS with a dedicated IST stack for double faults (Limine's GDT is not
  ours to keep).
* IDT with exception handlers; `panic` upgraded to dump registers and a stack
  trace through the frame-pointer chain.
* 8259 PIC remap to vectors 32–47 and a PIT-driven tick at 100 Hz; then
  interrupts enabled for the first time (`sti`), which is the first point at
  which `-mno-red-zone` and interrupt-safe locking actually matter.
* A monotonic uptime counter and a `sleep`-style busy wait replacing raw spin
  limits in driver code.
* Tests: exception injection from the guest (e.g. deliberate `int3`, divide by
  zero) asserted from the serial log; a host-side test for the tick arithmetic.

Exit criteria: a boot log showing ≥ 100 ticks with interrupts on, a handled
divide-by-zero that panics cleanly with a useful register dump, and no warnings.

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
