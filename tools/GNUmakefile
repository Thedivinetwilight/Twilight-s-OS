# Twilight OS engineering checks.
#
# These run against the already-built kernel image and enforce the structural
# properties the boot path depends on.  `make audit` in the repository root
# invokes this file.

SHELL := /bin/bash
.SUFFIXES:
.DELETE_ON_ERROR:

ROOT   := $(patsubst %/,%,$(dir $(abspath $(lastword $(MAKEFILE_LIST)))))/..
KERNEL := $(ROOT)/kernel/bin/twilight.elf
PYTHON ?= python3
READELF ?= readelf
NM ?= nm

.PHONY: audit
audit: elf-structure sections warnings

.PHONY: elf-structure
elf-structure: $(KERNEL)
	$(PYTHON) $(ROOT)/tools/audit.py $(KERNEL) --readelf $(READELF) --nm $(NM)

.PHONY: sections
sections: $(KERNEL)
	@echo "=== section to segment mapping ==="
	$(READELF) -lW $(KERNEL) | sed -n '/Section to Segment/,$$p'
	@echo "=== section headers ==="
	$(READELF) -SW $(KERNEL) | sed -n '1,40p'

.PHONY: warnings
warnings:
	@echo "=== toolchain ==="
	@$(CC) --version | head -1 || true
	@$(LD) --version | head -1 || true
	@echo "note: the kernel is compiled with -Werror, so any warning is a build failure"

.PHONY: clean
clean:
	@true
