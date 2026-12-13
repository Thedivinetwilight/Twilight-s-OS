/* SPDX-License-Identifier: MIT */
/*
 * 16550-compatible UART driver (COM1).
 */
#ifndef TWILIGHT_KERNEL_INCLUDE_SERIAL_H
#define TWILIGHT_KERNEL_INCLUDE_SERIAL_H

#include <types.h>

#define SERIAL_COM1 0x3F8

/* Returns true when the UART initialised and a loopback self-test passed. */
TWILIGHT_NODISCARD bool serial_init(uint16_t port);

/* Emit one byte, waiting (bounded) for the transmit holding register. */
void serial_putc(char c);

/* Emit a NUL-terminated string. */
void serial_write(const char *s);

/* Emit exactly `count` bytes, including embedded NULs. */
void serial_write_n(const char *s, size_t count);

/* Reader used by the self-test to verify data integrity.  False if none pending. */
bool serial_selftest_pass(void);

#endif /* TWILIGHT_KERNEL_INCLUDE_SERIAL_H */
