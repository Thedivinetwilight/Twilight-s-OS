/* SPDX-License-Identifier: MIT */
#ifndef TWILIGHT_KERNEL_INCLUDE_KPRINTF_IMPL_H
#define TWILIGHT_KERNEL_INCLUDE_KPRINTF_IMPL_H

#include <io.h>
#include <log.h>
#include <serial.h>
#include <stdarg.h>
#include <string.h>
#include <types.h>

/*
 * Bounded kernel formatter.
 *
 * Supported conversions: %s %c %d %i %u %x %X %p %%.  Field width and
 * precision are not supported (they are rejected by printing '%' followed by
 * the offending character), which keeps the implementation small and free of
 * silent truncation bugs.  Output is written directly to the serial console;
 * there is no ring buffer yet because interrupts are disabled throughout boot.
 */

/* Cap a single formatted chunk so a bad argument cannot spin forever. */
#define KPRINTF_MAX_STRING 4096u

static log_level_t g_level = LOG_LEVEL_INFO;

void log_init(void) {
    g_level = LOG_LEVEL_INFO;
}

void log_level_set(log_level_t level) {
    g_level = level;
}

static void emit(const char *s, size_t len) {
    serial_write_n(s, len);
}

static void emit_str(const char *s) {
    if (s == NULL) {
        emit("(null)", 6);
        return;
    }
    size_t len = strnlen(s, KPRINTF_MAX_STRING);
    emit(s, len);
}

static size_t format_u64(char *buf, uint64_t value, unsigned base, bool upper) {
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char tmp[24];
    size_t n = 0;

    if (value == 0u) {
        buf[0] = '0';
        return 1;
    }

    while (value != 0u) {
        tmp[n++] = digits[value % base];
        value /= base;
    }

    for (size_t i = 0; i < n; i++) {
        buf[i] = tmp[n - 1 - i];
    }
    return n;
}

static size_t format_i64(char *buf, int64_t value) {
    if (value < 0) {
        buf[0] = '-';
        uint64_t magnitude = (uint64_t)(-(value + 1)) + 1u;   /* avoids INT64_MIN UB */
        return 1 + format_u64(buf + 1, magnitude, 10, false);
    }
    return format_u64(buf, (uint64_t)value, 10, false);
}

/* Forward declaration: the public wrappers below all share this core. */
static void vkprintf(const char *fmt, va_list args);

void kprintf(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vkprintf(fmt, args);
    va_end(args);
}

/*
 * Length modifiers are honoured so that the format string means exactly what
 * the C standard says it means (and what -Wformat=2 type-checks against):
 * passing a `long long` to "%llu" and reading it as `int` would be undefined
 * behaviour, so each modifier selects the matching va_arg type.
 */
typedef enum {
    LENGTH_INT,
    LENGTH_LONG,
    LENGTH_LONG_LONG,
    LENGTH_SIZE,
} length_modifier_t;

void kprintf_v(const char *fmt, __builtin_va_list args) {
    va_list copy;
    va_copy(copy, args);
    vkprintf(fmt, copy);
    va_end(copy);
}

static void vkprintf(const char *fmt, va_list args) {
    if (fmt == NULL) {
        return;
    }

    for (const char *p = fmt; *p != '\0'; p++) {
        if (*p != '%') {
            emit(p, 1);
            continue;
        }

        p++;

        length_modifier_t length = LENGTH_INT;
        for (;;) {
            if (p[0] == 'l' && p[1] == 'l') {
                length = LENGTH_LONG_LONG;
                p += 2;
            } else if (p[0] == 'l') {
                length = LENGTH_LONG;
                p += 1;
            } else if (p[0] == 'z') {
                length = LENGTH_SIZE;
                p += 1;
            } else if (p[0] == 'j' || p[0] == 't') {
                length = LENGTH_LONG_LONG;
                p += 1;
            } else if (p[0] == 'h') {
                /* Promoted to int by the default argument promotions. */
                p += (p[1] == 'h') ? 2 : 1;
            } else {
                break;
            }
        }

        char buf[24];
        switch (*p) {
        case '\0':
            return;
        case '%':
            emit("%", 1);
            break;
        case 's': {
            emit_str(va_arg(args, const char *));
            break;
        }
        case 'c': {
            char c = (char)va_arg(args, int);
            emit(&c, 1);
            break;
        }
        case 'd':
        case 'i': {
            long long value;
            switch (length) {
            case LENGTH_LONG:
                value = va_arg(args, long);
                break;
            case LENGTH_LONG_LONG:
                value = va_arg(args, long long);
                break;
            case LENGTH_SIZE:
                value = (long long)va_arg(args, size_t);
                break;
            default:
                value = va_arg(args, int);
                break;
            }
            emit(buf, format_i64(buf, value));
            break;
        }
        case 'u':
        case 'x':
        case 'X': {
            unsigned long long value;
            switch (length) {
            case LENGTH_LONG:
                value = va_arg(args, unsigned long);
                break;
            case LENGTH_LONG_LONG:
                value = va_arg(args, unsigned long long);
                break;
            case LENGTH_SIZE:
                value = va_arg(args, size_t);
                break;
            default:
                value = va_arg(args, unsigned int);
                break;
            }
            unsigned base = (*p == 'u') ? 10u : 16u;
            emit(buf, format_u64(buf, value, base, *p == 'X'));
            break;
        }
        case 'p': {
            uintptr_t value = (uintptr_t)va_arg(args, void *);
            emit("0x", 2);
            emit(buf, format_u64(buf, (uint64_t)value, 16, false));
            break;
        }
        default:
            /* Unknown conversion: report it verbatim rather than guessing. */
            emit("%", 1);
            emit(p, 1);
            break;
        }
    }
}

static void vlog(log_level_t level, const char *prefix, const char *fmt, va_list args) {
    if (level < g_level) {
        return;
    }
    /* Single-shot prefix write keeps lines atomic on the serial link. */
    emit_str(prefix);
    vkprintf(fmt, args);
    emit("\n", 1);
}

void log_info(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vlog(LOG_LEVEL_INFO, "[ info ] ", fmt, args);
    va_end(args);
}

void log_warn(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vlog(LOG_LEVEL_WARN, "[ warn ] ", fmt, args);
    va_end(args);
}

void log_error(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vlog(LOG_LEVEL_ERROR, "[error ] ", fmt, args);
    va_end(args);
}

void panic(const char *file, int line, const char *fmt, ...) {
    va_list args;

    emit("\n", 1);
    emit_str("[PANIC ] Twilight OS kernel panic\n");
    emit_str("[PANIC ] location: ");
    emit_str(file != NULL ? file : "<unknown>");
    emit_str(":");
    char buf[24];
    emit(buf, format_i64(buf, line));
    emit("\n", 1);
    emit_str("[PANIC ] reason: ");

    va_start(args, fmt);
    vkprintf(fmt, args);
    va_end(args);

    emit("\n[PANIC ] system halted\n", 24);
    cpu_halt_forever();
}

#endif /* TWILIGHT_KERNEL_INCLUDE_KPRINTF_IMPL_H */
