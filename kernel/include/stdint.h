/* SPDX-License-Identifier: MIT */
/*
 * Freestanding <stdint.h> shim.
 *
 * The upstream Limine protocol header includes <stdint.h>; the kernel builds
 * with -nostdinc, so this shim provides exactly the fixed-width types that
 * header and the rest of the kernel use.  It is type-compatible with the
 * definitions in <types.h> and must stay that way.
 */
#ifndef TWILIGHT_KERNEL_INCLUDE_STDINT_H
#define TWILIGHT_KERNEL_INCLUDE_STDINT_H

typedef signed char        int8_t;
typedef unsigned char      uint8_t;
typedef signed short       int16_t;
typedef unsigned short     uint16_t;
typedef signed int         int32_t;
typedef unsigned int       uint32_t;
typedef signed long long   int64_t;
typedef unsigned long long uint64_t;

typedef signed long        intptr_t;
typedef unsigned long      uintptr_t;
typedef unsigned long      uintmax_t;
typedef signed long        intmax_t;

#endif /* TWILIGHT_KERNEL_INCLUDE_STDINT_H */
