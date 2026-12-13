/* SPDX-License-Identifier: MIT */
#include <io.h>
#include <serial.h>
#include <types.h>

/* 16550 register offsets relative to the port base. */
#define UART_REG_DATA        0
#define UART_REG_IER         1
#define UART_REG_FCR         2
#define UART_REG_LCR         3
#define UART_REG_MCR         4
#define UART_REG_LSR         5
#define UART_REG_SCRATCH     7

#define UART_LSR_DATA_READY  0x01
#define UART_LSR_THR_EMPTY   0x20

#define UART_LCR_DLAB        0x80
#define UART_LCR_8N1         0x03
#define UART_MCR_LOOPBACK    0x10
#define UART_MCR_OUT2        0x08
#define UART_FCR_ENABLE      0x01
#define UART_FCR_CLEAR       0x06

/* 115200 baud with a 1.8432 MHz divisor clock. */
#define UART_DIVISOR_LOW     0x01
#define UART_DIVISOR_HIGH    0x00

/* Never spin forever if the UART is absent or wedged. */
#define UART_SPIN_LIMIT      100000u

static uint16_t g_port = SERIAL_COM1;
static bool g_initialised = false;

static bool uart_transmit_ready(void) {
    for (uint32_t i = 0; i < UART_SPIN_LIMIT; i++) {
        if ((inb((uint16_t)(g_port + UART_REG_LSR)) & UART_LSR_THR_EMPTY) != 0u) {
            return true;
        }
    }
    return false;
}

bool serial_init(uint16_t port) {
    g_port = port;

    outb((uint16_t)(port + UART_REG_IER), 0x00);   /* no interrupts */
    outb((uint16_t)(port + UART_REG_LCR), UART_LCR_DLAB);
    outb((uint16_t)(port + UART_REG_DATA), UART_DIVISOR_LOW);
    outb((uint16_t)(port + UART_REG_IER), UART_DIVISOR_HIGH);
    outb((uint16_t)(port + UART_REG_LCR), UART_LCR_8N1);
    outb((uint16_t)(port + UART_REG_FCR), UART_FCR_ENABLE | UART_FCR_CLEAR);
    outb((uint16_t)(port + UART_REG_MCR), UART_MCR_OUT2);

    /*
     * Loopback self-test.
     *
     * The pattern is deliberately shorter than the 16-byte transmit FIFO, and
     * every byte waits for the holding register to drain before the next one is
     * written: writing faster than the UART shifts bits out overruns the FIFO
     * and silently drops bytes, which would turn a working UART into a failed
     * self-test.  Each transmitted byte is looped back into the receive path
     * and compared.
     */
    static const char pattern[] = "TWILIGHT";
    const size_t pattern_len = sizeof(pattern) - 1u;

    outb((uint16_t)(port + UART_REG_MCR), (uint8_t)(UART_MCR_LOOPBACK | UART_MCR_OUT2));

    for (size_t i = 0; i < pattern_len; i++) {
        if (!uart_transmit_ready()) {
            outb((uint16_t)(port + UART_REG_MCR), UART_MCR_OUT2);
            g_initialised = false;
            return false;
        }
        outb((uint16_t)(port + UART_REG_DATA), (uint8_t)pattern[i]);
    }

    bool ok = true;
    for (size_t i = 0; i < pattern_len; i++) {
        uint8_t received = 0;
        bool ready = false;
        for (uint32_t spin = 0; spin < UART_SPIN_LIMIT; spin++) {
            if ((inb((uint16_t)(port + UART_REG_LSR)) & UART_LSR_DATA_READY) != 0u) {
                received = inb((uint16_t)(port + UART_REG_DATA));
                ready = true;
                break;
            }
        }
        if (!ready || received != (uint8_t)pattern[i]) {
            ok = false;
            break;
        }
    }

    /* Leave loopback and discard anything still latched. */
    outb((uint16_t)(port + UART_REG_MCR), UART_MCR_OUT2);
    for (uint32_t spin = 0; spin < UART_SPIN_LIMIT; spin++) {
        if ((inb((uint16_t)(port + UART_REG_LSR)) & UART_LSR_DATA_READY) == 0u) {
            break;
        }
        (void)inb((uint16_t)(port + UART_REG_DATA));
    }

    g_initialised = ok;
    return ok;
}

void serial_putc(char c) {
    if (!g_initialised && g_port == 0u) {
        return;
    }
    if (c == '\n') {
        if (uart_transmit_ready()) {
            outb((uint16_t)(g_port + UART_REG_DATA), (uint8_t)'\r');
        }
    }
    if (uart_transmit_ready()) {
        outb((uint16_t)(g_port + UART_REG_DATA), (uint8_t)c);
    }
}

void serial_write(const char *s) {
    if (s == NULL) {
        return;
    }
    while (*s != '\0') {
        serial_putc(*s++);
    }
}

void serial_write_n(const char *s, size_t count) {
    if (s == NULL) {
        return;
    }
    for (size_t i = 0; i < count; i++) {
        char c = s[i];
        if (c == '\n') {
            if (uart_transmit_ready()) {
                outb((uint16_t)(g_port + UART_REG_DATA), (uint8_t)'\r');
            }
        }
        if (uart_transmit_ready()) {
            outb((uint16_t)(g_port + UART_REG_DATA), (uint8_t)c);
        }
    }
}

bool serial_selftest_pass(void) {
    return g_initialised;
}
