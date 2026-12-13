/* SPDX-License-Identifier: MIT */
/*
 * Freestanding <stdarg.h> shim for x86-64 System V.
 *
 * It re-exports the compiler's own variadic builtins so that code compiled with
 * -nostdinc behaves exactly as it would with the hosted header, while remaining
 * compatible with the hosted header when the same sources are built for the
 * host unit tests (where both may be included).
 */
#ifndef TWILIGHT_KERNEL_INCLUDE_STDARG_H
#define TWILIGHT_KERNEL_INCLUDE_STDARG_H

typedef __builtin_va_list __gnuc_va_list;
typedef __builtin_va_list va_list;

#ifndef va_start
#define va_start(ap, last) __builtin_va_start(ap, last)
#endif
#ifndef va_end
#define va_end(ap)         __builtin_va_end(ap)
#endif
#ifndef va_arg
#define va_arg(ap, type)   __builtin_va_arg(ap, type)
#endif
#ifndef va_copy
#define va_copy(dest, src) __builtin_va_copy(dest, src)
#endif

#endif /* TWILIGHT_KERNEL_INCLUDE_STDARG_H */
