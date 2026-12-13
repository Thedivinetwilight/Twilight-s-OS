# Twilight OS — Boot Testing

How a boot is proven, and what the harness does and does not establish.

---

## 1. Harness

`tools/run_qemu.py` boots an image under QEMU with OVMF and captures the serial
log. It returns 0 only if the log satisfies a marker assertion; a build that
merely compiles is never reported as a boot.

```
qemu-system-x86_64 -M q35 -m 512M -accel tcg -no-reboot -display none
  -drive if=pflash,unit=0,format=raw,file=<firmware>/edk2-x86_64-code.fd,readonly=on
  -drive if=pflash,unit=1,format=raw,file=<logs>/OVMF_VARS.fd
  -serial file:<log> -monitor none
  (-cdrom build/twilight.iso -boot d      # ISO path
 | -drive file=…iso.img,format=raw,if=ide,index=0)   # disk path
```

The command line is echoed into the run output so any result can be reproduced
from the log. The run terminates as soon as the log is complete (plus a 1 s
settle), otherwise at `--timeout` (default 90 s). Guest time to a full banner is
roughly 4 s under TCG.

`OVMF_VARS.fd` is re-seeded from the OVMF template at the start of every run.
The template is copied verbatim rather than zero-filled: its header contains
meaningful zero bytes and an `0xFF` region, and rewriting either leaves OVMF
unable to reach its boot manager.

## 2. Assertions

| Target | Media | Required | Forbidden |
|---|---|---|---|
| `make boot` | raw FAT12 ESP | `TWILIGHT OS 0.0.1`, `kernel entry reached`, `serial console online`, `memory map`, `BOOT OK` | `BOOT FAILED`, `PANIC`, `No bootable device` |
| `make boot-iso` | ISO 9660 / El Torito | same | same |
| `make boot-negative` | either, with a rejecting kernel | `PANIC`, `boot information validation failed`, `system halted` | `BOOT OK` |

The negative test exists because "handles invalid boot information safely" is a
requirement, and a passing boot cannot demonstrate it. The rejecting kernel is
the same source tree compiled with `-DTWILIGHT_TEST_INVALID_BOOT_INFO`; nothing
is stubbed or simulated.

## 3. Expected successful log

Disk boot (`build/logs/boot-disk.log`), abridged after the memory map dump:

```
[BOOT  ] Twilight OS 0.0.1 kernel entry reached
[BOOT  ] serial console online (COM1, 115200 8N1)
[ info ] Limine base revision 6 accepted by bootloader
[ info ] registered base revision: 6
[ info ] bootloader: Limine 12.9.6
[ info ] firmware type: 2
[ info ] HHDM offset: 0xffff800000000000
[ info ] memory map: 36 entries
[ info ] memmap[0..35] base=… length=… type=…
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

--- boot verdict ---
BOOT TEST: PASS
```

The ISO path produces the same kernel output; only Limine's own pre-handoff
diagnostics differ (the El Torito device path makes them terser).

Negative test (`build/logs/boot-negative.log`) ends with:

```
[error ] self-test: rejecting bootloader memory map on purpose
[PANIC ] Twilight OS kernel panic
[PANIC ] location: kmain:0
[PANIC ] reason: boot information validation failed: self-test: boot information rejected
[PANIC ] system halted

--- boot verdict (negative test) ---
NEGATIVE BOOT TEST: PASS (invalid boot information handled safely)
```

---

## 4. Limine integration caveats found during verification

These are recorded because they are the failure modes that cost the most time
and are not obvious from the Limine documentation.

### 4.1 Configuration search path

`path:` in `limine.conf` is resolved on the *boot volume*, so it is written as
`boot():/boot/twilight.elf` rather than as a filesystem path. On the El Torito
path Limine cannot always identify a volume, and then falls back to scanning.
For that reason `mkimage.py` writes the config to `/LIMINE.CONF`,
`/EFI/LIMINE/LIMINE.CONF` and `/BOOT/LIMINE.CONF`. Missing copies produce
"Default entry is not valid" and an immediate halt — a failure that looks like a
broken kernel but happens before the kernel is ever loaded.

### 4.2 Unattended boot

`limine.conf` sets `timeout: 0` and `default_entry: 1`. Without both, the
bootloader waits at a menu and a headless run times out with an empty log.

### 4.3 Serial mirroring

`serial: yes` and `serial_baudrate: 115200` mirror Limine's diagnostics to COM1,
which is why a boot log contains the bootloader's handoff lines before the
kernel's first line. The harness relies on this to distinguish "kernel did not
run" from "kernel ran and failed".

### 4.4 Directory record padding — a real defect found here

The first ISO produced by `tools/iso9660.py` did not boot, and pycdlib reported
invalid padding while walking the root directory. Cause: the record-length byte
of a directory record was set to `33 + len(identifier)` (the unpadded size)
instead of the padded, even size mandated by ECMA-119 §9.1. Because every
following record then started one byte early, the root directory parsed as
garbage from the third entry onward, and Limine could not match the volume to
boot from. Writing the padded length fixed both the parser complaint and the
boot.

Two earlier attempts to blame the *reader* for mis-parsing both-endian fields
were wrong: the both-endian field is 8 bytes and therefore must be read as
`[10:14]` little-endian or `[14:18]` big-endian, never as one 4-byte window.

### 4.5 Provenance

The vendored bootloader binaries are Limine **12.9.6** (`third_party/limine/bin`:
`BOOTX64.EFI`, `limine-uefi-cd.bin`, plus the BIOS set). They were obtained
during this milestone; the exact release artefact hashes are recorded in
`AUDIT-0.0.1.md`. `kernel/include/limine.h` is the upstream
`limine-protocol` header, byte-identical (`sha256
bd2fa78d45353725952d7f9bd1fec17e3e19e4721af95f961d4d6b9285a1ffeb`), so the
protocol structures are not a transcription.

---

## 5. Limitations of this evidence

* All results are from QEMU 11.0.2 with OVMF under `-accel tcg`. **No physical
  hardware has been tested.** Timing-sensitive behaviour under TCG (notably
  UART readiness) is not representative of real hardware, which is why every
  UART wait is bounded by a spin limit rather than assumed.
* The guest has 512 MiB of RAM and an OVMF-provided framebuffer; memory totals
  in the banner (464 MiB usable, top of RAM 510 MiB) are specific to that
  configuration and will differ elsewhere. They are diagnostics, not
  assertions.
* The ISO boot parses through QEMU's El Torito support; differences between it
  and a real optical drive or USB firmware are not covered.
* Boot verification stops at "banner printed, then `cli; hlt`". Nothing after
  that point exists in 0.0.1, so no further behaviour is claimed.
