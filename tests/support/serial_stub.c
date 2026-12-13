/* SPDX-License-Identifier: MIT */
/*
 * Host implementation of the kernel serial API (see <serial.h>).
 *
 * Output is accumulated in a fixed buffer so tests can assert on exactly what
 * the formatter produced, including newline translation.
 */
#include <serial.h>
#include <string.h>
#include <types.h>

#include "serial_stub.h"

#define STUB_BUFFER_SIZE 8192
#define STUB_FLUSH_WATERMARK (STUB_BUFFER_SIZE - 256)

static char g_buffer[STUB_BUFFER_SIZE];
static size_t g_length;

void stub_serial_reset(void) {
    g_length = 0;
    g_buffer[0] = '\0';
}

const char *stub_serial_buffer(void) {
    return g_buffer;
}

static void push(char c) {
    if (g_length >= STUB_FLUSH_WATERMARK) {
        return;
    }
    g_buffer[g_length++] = c;
    g_buffer[g_length] = '\0';
}

bool serial_init(uint16_t port) {
    (void)port;
    stub_serial_reset();
    return true;
}

void serial_putc(char c) {
    if (c == '\n') {
        push('\r');
    }
    push(c);
}

void serial_write(const char *s) {
    while (s != NULL && *s != '\0') {
        serial_putc(*s++);
    }
}

void serial_write_n(const char *s, size_t count) {
    for (size_t i = 0; i < count; i++) {
        serial_putc(s[i]);
    }
}

bool serial_selftest_pass(void) {
    return true;
}
