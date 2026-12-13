# Twilight OS — Building

Everything here was executed in the reference environment during the 0.0.1
audit. Commands are given exactly as they work in this repository.

---

## 1. Host requirements

| Tool | Version used | Required for |
|---|---|---|
| `gcc` | 12.2.0 (Debian 12.2.0-14+deb12u1) | kernel and host tests |
| `ld` (binutils) | GNU ld 2.40 | linking the kernel |
| `readelf`, `nm` | binutils 2.40 | `make audit` |
| `make` | GNU Make | build system |
| `python3` | 3.11 | image tools, QEMU runner |
| `qemu-system-x86_64` | 11.0.2 | boot tests only |
| OVMF (`edk2-x86_64-code.fd`) | shipped in `.tools/qemu/share/qemu` | boot tests only |

Building the image needs **only** gcc, binutils, make and python3. QEMU, OVMF
and pycdlib are needed only for boot tests and independent ISO validation.

### Reference-environment tool provisioning

The reference container has no package manager and no general network egress,
so the boot-test tools are obtained by script rather than by `apt`:

```sh
tools/provision_host_tools.sh          # install into .tools/ (git-ignored)
tools/provision_host_tools.sh --check  # verify, exit non-zero if incomplete
```

It is idempotent and installs:

* `qemu-system-x86_64` and OVMF from the statically linked musl build published
  on npm as `qemu-portable-linux-x64-musl` (QEMU 11.0.2);
* the musl dynamic loader (`/lib/ld-musl-x86_64.so.1`) those binaries need,
  built from `github.com/ifduyue/musl` at tag `v1.2.5`;
* `pycdlib` from PyPI, unpacked into `.tools/pycdlib`, used as the independent
  ISO reader.

Everything lands in `.tools/` (actually `$(TOOLS_CACHE)`) except the single musl
loader at `/lib/ld-musl-x86_64.so.1`. A transcript is kept in
`.tools/provision.log`. `make check-tools` fails with a pointer to this script
if QEMU or OVMF is missing.

> Provisioning lives in a script rather than in the Makefile on purpose: it
> reaches the network and writes outside the tree, so it must never be an
> implicit dependency of compiling the kernel.

---

## 2. Normal build

```sh
make            # kernel + boot media  (same as `make all`)
make kernel     # kernel/bin/twilight.elf only
make image      # build/twilight.iso + build/twilight.iso.img
make clean      # remove build products
make distclean  # also remove build/
make help       # list targets
```

`make` with no arguments builds the kernel and both boot media. Products:

```
kernel/bin/twilight.elf     62,240 B   freestanding ELF, entry 0xffffffff80001000
build/twilight.iso       5,136,384 B   UEFI-bootable ISO 9660 (El Torito EFI image)
build/twilight.iso.img   1,474,560 B   FAT12 superfloppy ESP, for disk boot
build/twilight.map                     linker map
build/logs/                            serial logs from boot tests
build/tests/                           host unit-test binary and objects
```

The image step prints a self-check:

```
ISO validation: 7 files verified
wrote …/build/twilight.iso (5136384 bytes)
wrote …/build/twilight.iso.img (1474560 bytes)
```

If pycdlib has not been provisioned the validation is skipped with a note; the
image is still produced, but the independent check did not run.

---

## 3. Boot media layout

Both media are produced by `tools/mkimage.py`, which uses two in-tree on-disk
format writers instead of `xorriso`/`mkfs.fat` (neither is available in the
reference environment).

### ISO 9660 (`tools/iso9660.py`)

```
/LIMINE.CONF                     Limine configuration (primary copy)
/EFIBOOT.IMG                     1.44 MiB FAT12 ESP, the El Torito EFI image
/EFI/BOOT/BOOTX64.EFI            Limine's UEFI binary
/EFI/LIMINE/LIMINE.CONF          config copy for firmware-generated paths
/BOOT/LIMINE.CONF                config copy for fallback scanning
/BOOT/TWILIGHT.ELF               the kernel
/BOOT/LIMINE/LIMINE-UEFI-CD.BIN  Limine CD support module
```

The same config is written to four paths because Limine finds its config by
volume identity when possible and by scanning when the boot device is an El
Torito image; supplying every location keeps both paths working. The El Torito
validation entry is platform `0xEF` (EFI), id `TWILIGHT OS UEFI BOOT`; the
initial entry boots with media type 0 (no emulation), sector count 2880, image
at LBA 22. (`0xF0` in `fat12.py` is a different field: the FAT12 media
descriptor in the BPB of the ESP itself.)

All dates in the ISO are fixed constants (`_DIR_DATE`, `_VD_DATE` in
`iso9660.py`) and directory records are emitted in a deterministic order, so
identical inputs give an identical image. Directory record length bytes carry the **padded** length
(ECMA-119 §9.1) — getting that wrong desynchronises real parsers even though the
image still "looks" right in a hex dump.

### FAT12 ESP (`tools/fat12.py`)

A 1.44 MiB superfloppy (2880 sectors, media descriptor `0xF0`, 512-byte
sectors) with `EFI/BOOT/BOOTX64.EFI`, `limine.conf` and `boot/twilight.elf`.
This is the layout real UEFI firmware boots from a disk, so the disk boot test
exercises it directly.

### Why both

The ISO exercises the El Torito EFI path that a burned CD/USB uses; the raw
disk exercises the plain ESP path. Both are tested because Limine 12.9.6 has
known device-path sensitivity on the El Torito path (see `BOOT_TESTING.md`), and
a single passing path would hide a regression in the other.

---

## 4. Build flags that matter

The full set is in the `Makefile` with a comment on every line. The ones a
reader is most likely to try removing:

| Flag | Removing it breaks |
|---|---|
| `-mno-red-zone` | the future interrupt handler (red zone would be clobbered) |
| `-mno-sse -mno-sse2 -mno-mmx -mno-80387` | nothing today, but the bootloader does not save FPU state; enabling them now would be a latent bug |
| `-mcmodel=kernel` | code model for the `0xffffffff80000000` base |
| `-fno-pie -fno-pic` | Limine would have to apply relocations |
| `-fno-stack-protector` | `%fs`-based canary with no TLS |
| `-ffunction-sections -fdata-sections` + `--gc-sections` | dead-code removal — which is why the audit checks that `panic` survives |
| `-ffile-prefix-map=$(ROOT)=.` | reproducibility (absolute paths in DWARF) |
| `--build-id=sha1` | reproducibility (must be content-derived, not a timestamp) |
| `-z noexecstack`, `-z max-page-size=0x1000` | no executable stack; page-aligned segments so each `PT_LOAD` gets its own protection |

---

## 5. Verification targets

```sh
make test           # host unit tests           → RESULT: PASS (86 checks)
make audit          # ELF/segment/section checks → AUDIT: PASS
make boot           # raw ESP boot test         → BOOT TEST: PASS
make boot-iso       # ISO/El Torito boot test   → BOOT TEST: PASS
make boot-negative  # invalid boot info test    → NEGATIVE BOOT TEST: PASS
make verify         # clean + all of the above, in dependency order
```

`make verify` is the acceptance gate. It runs `clean all test audit boot
boot-iso boot-negative` and stops at the first failure. Total runtime in the
reference environment is about 100 seconds, dominated by the three QEMU boots
(~4–5 s each of guest time, plus OVMF startup).

Boot logs are written to `build/logs/{boot-disk,boot-iso,boot-negative}.log`.

---

## 6. Reproducibility check

```sh
make clean && make all
sha256sum kernel/bin/twilight.elf build/twilight.iso build/twilight.iso.img > /tmp/a
make clean && make all
sha256sum kernel/bin/twilight.elf build/twilight.iso build/twilight.iso.img > /tmp/b
diff /tmp/a /tmp/b        # must be empty
```

Reproducibility holds for a fixed toolchain. Change `gcc`, `ld` or `python3`
and the hashes will legitimately change; record the versions alongside any
hash you publish. The hashes obtained during the 0.0.1 audit are in
`AUDIT-0.0.1.md`.

---

## 7. Troubleshooting

| Symptom | Cause and fix |
|---|---|
| `qemu not found at .tools/qemu/bin/qemu-system-x86_64` | run `tools/provision_host_tools.sh` |
| `qemu-system-x86_64: error while loading shared libraries: libc.musl-…` | musl loader missing; re-run the provisioning script |
| ISO validation skipped with a note | `pycdlib` not in `.tools/`; boot tests still work, independent validation did not run |
| `make clean` fails with "No rule to make target 'clean'" | a sub-`GNUmakefile` lost its `clean` target; `clean` recurses into `tests/` and `tools/` |
| Boot test times out with no kernel output | check that `limine.conf` still says `timeout: 0` and `path: boot():/boot/twilight.elf` |
| OVMF stops at the boot manager | stale `build/logs/OVMF_VARS.fd`; it is re-seeded from `edk2-i386-vars.fd` on each run, so delete it if a run was interrupted |
