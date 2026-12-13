/* SPDX-License-Identifier: MIT */
/*
 * Twilight OS - freestanding compiler/libc support declarations.
 *
 * The kernel is built with -ffreestanding -nostdlib -nostdinc, so no hosted C
 * library headers are available.  This header provides the small subset of
 * <stdint.h>/<stddef.h>/<stdbool.h>/<stdarg.h> semantics the kernel uses, and
 * declares the freestanding support routines implemented in src/lib.
 */
#ifndef TWILIGHT_KERNEL_INCLUDE_TYPES_H
#define TWILIGHT_KERNEL_INCLUDE_TYPES_H

typedef unsigned char      uint8_t;
typedef signed char        int8_t;
typedef unsigned short     uint16_t;
typedef signed short       int16_t;
typedef unsigned int       uint32_t;
typedef signed int         int32_t;
typedef unsigned long long uint64_t;
typedef signed long long   int64_t;

typedef unsigned long      uintptr_t;
typedef signed long        intptr_t;
typedef unsigned long      size_t;
typedef signed long        ssize_t;

typedef _Bool bool;
#define true  1
#define false 0

#define NULL ((void *)0)

#define UINT8_MAX  0xFFu
#define UINT16_MAX 0xFFFFu
#define UINT32_MAX 0xFFFFFFFFu
#define UINT64_MAX 0xFFFFFFFFFFFFFFFFull

#if __STDC_VERSION__ >= 201112L
#define TWILIGHT_NORETURN _Noreturn
#else
#define TWILIGHT_NORETURN __attribute__((noreturn))
#endif

#define TWILIGHT_NODISCARD __attribute__((warn_unused_result))
#define TWILIGHT_PRINTF(fmt, args) __attribute__((format(printf, fmt, args)))
#define TWILIGHT_UNUSED(x) ((void)(x))

#define TWILIGHT_PACKED __attribute__((packed))
#define TWILIGHT_ALIGNED(n) __attribute__((aligned(n)))
#define TWILIGHT_SECTION(s) __attribute__((section(s)))
#define TWILIGHT_USED __attribute__((used))

#define TWILIGHT_MIN(a, b) ((a) < (b) ? (a) : (b))
#define TWILIGHT_MAX(a, b) ((a) > (b) ? (a) : (b))

#endif /* TWILIGHT_KERNEL_INCLUDE_TYPES_H */
