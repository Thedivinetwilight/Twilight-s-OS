/* SPDX-License-Identifier: MIT */
/*
 * Host stand-ins for the kernel's hardware access.
 *
 * <serial.h> declares the UART entry points; the host build links this module
 * instead of kernel/src/boot/serial.c so formatted output can be captured in
 * memory and compared byte for byte.
 */
#ifndef TWILIGHT_TESTS_SERIAL_STUB_H
#define TWILIGHT_TESTS_SERIAL_STUB_H

#include <types.h>

/* Captured serial output for the current test. */
void stub_serial_reset(void);
const char *stub_serial_buffer(void);

#endif /* TWILIGHT_TESTS_SERIAL_STUB_H */
