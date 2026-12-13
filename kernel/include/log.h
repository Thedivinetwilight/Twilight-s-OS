/* SPDX-License-Identifier: MIT */
/*
 * Kernel console logging (serial only at 0.0.1).
 *
 * A minimal bounded formatter is implemented in-tree rather than pulling in a
 * printf implementation, so integer formatting in early boot is auditable and
 * cannot recurse into the C library.
 */
#ifndef TWILIGHT_KERNEL_INCLUDE_LOG_H
#define TWILIGHT_KERNEL_INCLUDE_LOG_H

#include <types.h>

typedef enum {
    LOG_LEVEL_INFO = 0,
    LOG_LEVEL_WARN = 1,
    LOG_LEVEL_ERROR = 2,
} log_level_t;

void log_init(void);
void log_level_set(log_level_t level);

/* Formatted output to the kernel console.  Supports %s %c %d %u %x %X %p %% */
TWILIGHT_PRINTF(1, 2) void kprintf(const char *fmt, ...);

/* Same formatter, taking an existing argument list (used by the log wrappers
 * and by the host unit tests). */
void kprintf_v(const char *fmt, __builtin_va_list args);

TWILIGHT_PRINTF(1, 2) void log_info(const char *fmt, ...);
TWILIGHT_PRINTF(1, 2) void log_warn(const char *fmt, ...);
TWILIGHT_PRINTF(1, 2) void log_error(const char *fmt, ...);

/*
 * Panic: prints the reason and the faulting location, then halts the CPU.
 * Never returns.
 */
TWILIGHT_PRINTF(3, 4) TWILIGHT_NORETURN void panic(const char *file, int line, const char *fmt, ...);

#define PANIC(...) panic(__FILE__, __LINE__, __VA_ARGS__)

#endif /* TWILIGHT_KERNEL_INCLUDE_LOG_H */
