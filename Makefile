# Twilight OS 0.0.1 - top level build system.
#
# Goals:
#   all       -> build the kernel and the UEFI boot image (build/twilight.iso)
#   kernel    -> build the freestanding kernel ELF (kernel/bin/twilight.elf)
#   image     -> build build/twilight.iso (Limine + kernel)
#   run       -> boot the image in QEMU/OVMF and capture the serial log
#   test      -> build and run the host unit tests
#   audit     -> static analysis / ELF structure checks
#   clean     -> remove build products (source tree is never modified)

SHELL := /bin/bash
.SUFFIXES:
.DELETE_ON_ERROR:
.NOTPARALLEL:

# ---------------------------------------------------------------------------
# Paths and toolchain
# ---------------------------------------------------------------------------
ROOT       := $(patsubst %/,%,$(dir $(abspath $(lastword $(MAKEFILE_LIST)))))
BUILD_DIR  ?= $(ROOT)/build
KERNEL_DIR := $(ROOT)/kernel
TOOLS_DIR  := $(ROOT)/tools
TESTS_DIR  := $(ROOT)/tests
IMAGE      := $(BUILD_DIR)/twilight.iso

CC         ?= gcc
LD         ?= ld
OBJCOPY    ?= objcopy
READELF    ?= readelf
NM         ?= nm
PYTHON     ?= python3

# Freestanding target flags.  Every flag here is load-bearing:
#   -ffreestanding/-nostdinc   no hosted headers, no builtin assumptions
#   -mno-red-zone              interrupt handlers must not clobber the red zone
#   -mno-sse/-mno-mmx/-mno-80387  FPU/SSE state is not saved by the bootloader
#   -mcmodel=kernel            code model matching the 0xffffffff80000000 base
#   -fno-pic/-fno-pie          no relocations the bootloader would have to fix
#   -fno-stack-protector       no %fs-based canary before TLS exists
#   -fno-common                catches tentative definitions at link time
KERNEL_CFLAGS := \
	-std=gnu11 \
	-ffreestanding \
	-fno-builtin \
	-fno-common \
	-fno-strict-aliasing \
	-fno-stack-protector \
	-fno-asynchronous-unwind-tables \
	-fno-unwind-tables \
	-fno-pic \
	-fno-pie \
	-fcf-protection=none \
	-fno-stack-clash-protection \
	-ffunction-sections \
	-fdata-sections \
	-m64 \
	-march=x86-64 \
	-mno-80387 \
	-mno-mmx \
	-mno-sse \
	-mno-sse2 \
	-mno-red-zone \
	-mcmodel=kernel \
	-O2 \
	-g \
	-nostdinc \
	-I$(KERNEL_DIR)/include

WARNINGS := \
	-Wall \
	-Wextra \
	-Wshadow \
	-Wundef \
	-Wstrict-prototypes \
	-Wmissing-prototypes \
	-Wmissing-declarations \
	-Wvla \
	-Wpointer-arith \
	-Wcast-align \
	-Wwrite-strings \
	-Wformat=2 \
	-Werror

# Reproducibility: strip build paths and timestamps from the objects.
REPRO_CFLAGS := -ffile-prefix-map=$(ROOT)=.

KERNEL_LDFLAGS := \
	-nostdlib \
	-static \
	-z noexecstack \
	-z max-page-size=0x1000 \
	--gc-sections \
	--build-id=sha1 \
	-Map=$(BUILD_DIR)/twilight.map \
	-T $(KERNEL_DIR)/arch/x86_64/linker.ld

KERNEL_SOURCES := \
	$(KERNEL_DIR)/src/main.c \
	$(KERNEL_DIR)/src/boot/boot_protocol.c \
	$(KERNEL_DIR)/src/boot/serial.c \
	$(KERNEL_DIR)/src/log/kprintf.c \
	$(KERNEL_DIR)/src/lib/string.c \
	$(KERNEL_DIR)/src/mm/memory.c

KERNEL_OBJECTS := $(patsubst $(KERNEL_DIR)/%.c,$(BUILD_DIR)/kernel/%.o,$(KERNEL_SOURCES))

KERNEL_ELF := $(KERNEL_DIR)/bin/twilight.elf

# ---------------------------------------------------------------------------
# Top level goals
# ---------------------------------------------------------------------------
.PHONY: all
all: image

.PHONY: kernel
kernel: $(KERNEL_ELF)

.PHONY: image
image: $(IMAGE)

$(KERNEL_ELF): $(KERNEL_OBJECTS) $(KERNEL_DIR)/arch/x86_64/linker.ld
	@mkdir -p $(dir $@)
	$(LD) $(KERNEL_LDFLAGS) -o $@ $(KERNEL_OBJECTS)
	@echo "[link ] $@"

$(BUILD_DIR)/kernel/%.o: $(KERNEL_DIR)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(KERNEL_CFLAGS) $(REPRO_CFLAGS) $(WARNINGS) -c $< -o $@
	@echo "[  cc ] $<"

$(IMAGE): $(KERNEL_ELF) $(ROOT)/limine.conf $(ROOT)/third_party/limine/bin/BOOTX64.EFI $(TOOLS_DIR)/mkimage.py
	@mkdir -p $(BUILD_DIR)
	$(PYTHON) $(TOOLS_DIR)/mkimage.py \
		--kernel $(KERNEL_ELF) \
		--config $(ROOT)/limine.conf \
		--limine $(ROOT)/third_party/limine/bin \
		--out $@
	@echo "[image] $@"

# ---------------------------------------------------------------------------
# Boot verification (QEMU + OVMF).  Requires tools/provision_host_tools.sh.
# ---------------------------------------------------------------------------
TOOLS_CACHE ?= $(ROOT)/.tools
QEMU        ?= $(TOOLS_CACHE)/qemu/bin/qemu-system-x86_64
FIRMWARE    ?= $(TOOLS_CACHE)/qemu/share/qemu
LOGS        ?= $(BUILD_DIR)/logs

.PHONY: check-tools
check-tools:
	@test -x "$(QEMU)" || { echo "qemu not found at $(QEMU)"; \
		echo "run: tools/provision_host_tools.sh"; exit 1; }
	@test -f "$(FIRMWARE)/edk2-x86_64-code.fd" || { \
		echo "OVMF not found in $(FIRMWARE)"; exit 1; }

# Boot from the raw UEFI disk image (the ESP layout real hardware uses).
.PHONY: boot
boot: image check-tools
	@mkdir -p $(LOGS)
	$(PYTHON) $(TOOLS_DIR)/run_qemu.py --qemu "$(QEMU)" --firmware-dir "$(FIRMWARE)" \
		--disk $(IMAGE).img --serial-log $(LOGS)/boot-disk.log --timeout 90

# Boot from the ISO through the El Torito EFI boot path.
.PHONY: boot-iso
boot-iso: image check-tools
	@mkdir -p $(LOGS)
	$(PYTHON) $(TOOLS_DIR)/run_qemu.py --qemu "$(QEMU)" --firmware-dir "$(FIRMWARE)" \
		--iso $(IMAGE) --serial-log $(LOGS)/boot-iso.log --timeout 90

# Negative boot test: an image whose kernel deliberately rejects the boot
# information must fail loudly and halt, never report success.
.PHONY: boot-negative
boot-negative: $(BUILD_DIR)/kernel-negative/twilight.elf check-tools
	@mkdir -p $(LOGS)
	$(PYTHON) $(TOOLS_DIR)/mkimage.py \
		--kernel $(BUILD_DIR)/kernel-negative/twilight.elf \
		--config $(ROOT)/limine.conf \
		--limine $(ROOT)/third_party/limine/bin \
		--out $(BUILD_DIR)/negative.iso >/dev/null
	$(PYTHON) $(TOOLS_DIR)/run_qemu.py --qemu "$(QEMU)" --firmware-dir "$(FIRMWARE)" \
		--disk $(BUILD_DIR)/negative.iso.img \
		--serial-log $(LOGS)/boot-negative.log --timeout 90 --expect-failure

# Kernel variant with the fault injection enabled.
$(BUILD_DIR)/kernel-negative/twilight.elf: $(KERNEL_SOURCES) $(KERNEL_DIR)/arch/x86_64/linker.ld
	@mkdir -p $(BUILD_DIR)/kernel-negative/obj
	@set -e; objects=""; \
	for src in $(KERNEL_SOURCES); do \
		obj=$(BUILD_DIR)/kernel-negative/obj/$$(echo $$src | sed "s|$(KERNEL_DIR)/||; s|/|_|g; s|\.c$$|.o|"); \
		$(CC) $(KERNEL_CFLAGS) $(REPRO_CFLAGS) $(WARNINGS) \
			-DTWILIGHT_TEST_INVALID_BOOT_INFO -c $$src -o $$obj; \
		objects="$$objects $$obj"; \
	done; \
	$(LD) $(KERNEL_LDFLAGS) -Map=$(BUILD_DIR)/kernel-negative/twilight.map \
		-o $@ $$objects

# Reproducibility: two clean builds must be byte-identical.
.PHONY: reproducible
reproducible:
	$(TOOLS_DIR)/reproduce.sh

# Full acceptance gate: build, unit tests, audit, both boot paths.
.PHONY: verify
verify: clean all test audit boot boot-iso boot-negative reproducible

# ---------------------------------------------------------------------------
# Unit tests (host build of the same freestanding sources)
# ---------------------------------------------------------------------------
.PHONY: test
test:
	$(MAKE) -C $(TESTS_DIR) test

.PHONY: audit
audit: kernel
	$(MAKE) -C $(TOOLS_DIR) audit

# ---------------------------------------------------------------------------
# Clean
# ---------------------------------------------------------------------------
.PHONY: clean
clean:
	rm -rf $(BUILD_DIR)/kernel $(BUILD_DIR)/kernel-negative
	rm -f $(KERNEL_ELF)
	rm -f $(IMAGE) $(BUILD_DIR)/twilight.map
	$(MAKE) -C $(TESTS_DIR) clean

.PHONY: distclean
distclean: clean
	rm -rf $(BUILD_DIR)

.PHONY: help
help:
	@echo "Twilight OS 0.0.1"
	@echo "  make            build kernel + UEFI image"
	@echo "  make kernel     build the kernel ELF only"
	@echo "  make image      build build/twilight.iso"
	@echo "  make test       run host unit tests"
	@echo "  make audit      run static analysis / ELF checks"
	@echo "  make boot       boot the disk image in QEMU/OVMF (serial log)"
	@echo "  make boot-iso   boot the ISO in QEMU/OVMF (serial log)"
	@echo "  make boot-negative  verify invalid boot information is handled safely"
	@echo "  make reproducible  two clean builds must be byte-identical"
	@echo "  make verify     full acceptance gate"
	@echo "  make clean      remove build products"
