/* SPDX-License-Identifier: MIT */
/*
 * x86-64 port I/O and basic CPU primitives.
 *
 * Everything here is inline assembly; there is no architecture HAL yet, and at
 * 0.0.1 the kernel is x86-64 only by design (see docs/ARCHITECTURE.md).
 */
#ifndef TWILIGHT_KERNEL_INCLUDE_IO_H
#define TWILIGHT_KERNEL_INCLUDE_IO_H

#include <types.h>

static inline void outb(uint16_t port, uint8_t value) {
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void io_wait(void) {
    /* Port 0x80 is conventionally used for a short I/O delay. */
    __asm__ volatile("outb %0, %1" : : "a"((uint8_t)0), "Nd"((uint16_t)0x80));
}

/* Halt the CPU until the next interrupt, repeatedly.  Never returns. */
static inline TWILIGHT_NORETURN void cpu_halt_forever(void) {
    for (;;) {
        __asm__ volatile("cli; hlt" : : : "memory");
    }
}

static inline void cpu_relax(void) {
    __asm__ volatile("pause" : : : "memory");
}

#endif /* TWILIGHT_KERNEL_INCLUDE_IO_H */
