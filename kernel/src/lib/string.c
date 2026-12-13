/* SPDX-License-Identifier: MIT */
#ifndef TWILIGHT_KERNEL_INCLUDE_STRING_IMPL_H
#define TWILIGHT_KERNEL_INCLUDE_STRING_IMPL_H

#include <string.h>
#include <types.h>

/*
 * Freestanding memory and string routines.
 *
 * A naive byte loop here would be turned back into a call to memcpy()/memset()
 * by the compiler (recursion), so the hot loops use a small amount of inline
 * assembly or are compiled with the relevant optimisations disabled through
 * volatile accesses.  Correctness comes first at this stage of the project;
 * the routines are used during early boot only, and can be replaced with
 * hand-tuned versions when the memory subsystem exists.
 */

void *memcpy(void *dest, const void *src, size_t count) {
    uint8_t *d = (uint8_t *)dest;
    const uint8_t *s = (const uint8_t *)src;

    /* Copy 8 bytes at a time when both sides are naturally aligned. */
    if (((uintptr_t)d % 8u) == 0u && ((uintptr_t)s % 8u) == 0u) {
        while (count >= 8u) {
            *(uint64_t *)d = *(const uint64_t *)s;
            d += 8;
            s += 8;
            count -= 8;
        }
    }

    while (count-- > 0u) {
        *d++ = *s++;
    }

    return dest;
}

void *memmove(void *dest, const void *src, size_t count) {
    uint8_t *d = (uint8_t *)dest;
    const uint8_t *s = (const uint8_t *)src;

    if (d == s || count == 0u) {
        return dest;
    }

    if (d < s) {
        return memcpy(dest, src, count);
    }

    /* Overlapping, destination after source: copy backwards. */
    d += count;
    s += count;
    while (count-- > 0u) {
        *--d = *--s;
    }

    return dest;
}

void *memset(void *dest, int value, size_t count) {
    uint8_t *d = (uint8_t *)dest;
    uint8_t byte = (uint8_t)value;

    if (((uintptr_t)d % 8u) == 0u) {
        uint64_t pattern = ((uint64_t)byte << 56) | ((uint64_t)byte << 48) |
                           ((uint64_t)byte << 40) | ((uint64_t)byte << 32) |
                           ((uint64_t)byte << 24) | ((uint64_t)byte << 16) |
                           ((uint64_t)byte << 8) | (uint64_t)byte;
        while (count >= 8u) {
            *(uint64_t *)d = pattern;
            d += 8;
            count -= 8;
        }
    }

    while (count-- > 0u) {
        *d++ = byte;
    }

    return dest;
}

int memcmp(const void *lhs, const void *rhs, size_t count) {
    const uint8_t *a = (const uint8_t *)lhs;
    const uint8_t *b = (const uint8_t *)rhs;

    for (size_t i = 0; i < count; i++) {
        if (a[i] != b[i]) {
            return (int)a[i] - (int)b[i];
        }
    }

    return 0;
}

size_t strlen(const char *s) {
    size_t n = 0;
    while (s[n] != '\0') {
        n++;
    }
    return n;
}

size_t strnlen(const char *s, size_t max) {
    size_t n = 0;
    while (n < max && s[n] != '\0') {
        n++;
    }
    return n;
}

int strcmp(const char *lhs, const char *rhs) {
    while (*lhs != '\0' && *lhs == *rhs) {
        lhs++;
        rhs++;
    }
    return (int)(uint8_t)*lhs - (int)(uint8_t)*rhs;
}

int strncmp(const char *lhs, const char *rhs, size_t max) {
    for (size_t i = 0; i < max; i++) {
        if (lhs[i] != rhs[i] || lhs[i] == '\0') {
            return (int)(uint8_t)lhs[i] - (int)(uint8_t)rhs[i];
        }
    }
    return 0;
}

char *strcpy(char *dest, const char *src) {
    char *d = dest;
    while ((*d++ = *src++) != '\0') {
    }
    return dest;
}

#endif /* TWILIGHT_KERNEL_INCLUDE_STRING_IMPL_H */
