# Twilight OS host unit tests.
#
# The same freestanding kernel sources used by the image are compiled for the
# host and linked against a tiny test harness, so that logic which cannot be
# exercised under QEMU (formatting, memory-map classification, boot validation)
# is still covered.  Hardware-touching code (port I/O) is replaced by fakes in
# support/ through a small seam, not by modifying the kernel sources.

SHELL := /bin/bash
.SUFFIXES:
.DELETE_ON_ERROR:

ROOT     := $(patsubst %/,%,$(dir $(abspath $(lastword $(MAKEFILE_LIST)))))/..
BUILD    := $(ROOT)/build/tests
KERNEL   := $(ROOT)/kernel
TESTS    := $(ROOT)/tests

CC       ?= gcc

# Host build: not freestanding (the harness needs a hosted libc for stdout),
# but the kernel sources are compiled with the same language level and every
# warning enabled, and -DTWILIGHT_UNIT_TESTS selects the test seams.
HOST_CFLAGS := -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wshadow -Wundef \
	-Wstrict-prototypes -Wmissing-prototypes -Wvla -Wformat=2 \
	-DTWILIGHT_UNIT_TESTS \
	-I$(KERNEL)/include -I$(TESTS)/support

SOURCES := \
	$(TESTS)/test_main.c \
	$(TESTS)/test_kprintf.c \
	$(TESTS)/test_memory.c \
	$(TESTS)/test_boot_protocol.c \
	$(TESTS)/support/serial_stub.c \
	$(KERNEL)/src/log/kprintf.c \
	$(KERNEL)/src/lib/string.c \
	$(KERNEL)/src/mm/memory.c \
	$(KERNEL)/src/boot/boot_protocol.c

OBJECTS := $(patsubst $(ROOT)/%.c,$(BUILD)/%.o,$(SOURCES))
BINARY  := $(BUILD)/twilight-tests

.PHONY: all
all: $(BINARY)

$(BINARY): $(OBJECTS)
	$(CC) $(OBJECTS) -o $@

$(BUILD)/%.o: $(ROOT)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -c $< -o $@

.PHONY: test
test: $(BINARY)
	$(BINARY)

.PHONY: clean
clean:
	rm -rf $(BUILD)
