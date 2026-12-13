/* SPDX-License-Identifier: MIT */
/*
 * Minimal freestanding string/memory routines.
 *
 * The compiler emits calls to memcpy/memmove/memset/memcmp even in freestanding
 * mode (for structure copies and initialisers), so these must exist.  The
 * implementations are deliberately simple but are written to be optimised by
 * GCC into reasonable code (word-wise copy when alignment allows).
 */
#ifndef TWILIGHT_KERNEL_INCLUDE_STRING_H
#define TWILIGHT_KERNEL_INCLUDE_STRING_H

#include <types.h>

void *memcpy(void *dest, const void *src, size_t count);
void *memmove(void *dest, const void *src, size_t count);
void *memset(void *dest, int value, size_t count);
int memcmp(const void *lhs, const void *rhs, size_t count);

size_t strlen(const char *s);
size_t strnlen(const char *s, size_t max);
int strcmp(const char *lhs, const char *rhs);
int strncmp(const char *lhs, const char *rhs, size_t max);
char *strcpy(char *dest, const char *src);

#endif /* TWILIGHT_KERNEL_INCLUDE_STRING_H */
