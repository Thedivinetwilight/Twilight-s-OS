/* SPDX-License-Identifier: MIT */
#ifndef TWILIGHT_KERNEL_INCLUDE_CTYPE_IMPL_H
#define TWILIGHT_KERNEL_INCLUDE_CTYPE_IMPL_H

#include <types.h>

/*
 * Optionally-built libc subset used by the host unit-test target.
 *
 * The kernel itself never calls these; the test binary is linked against the
 * same freestanding code but runs on the host, where a few symbols that GCC's
 * static initialisers/format handling reference may be needed.  This file is
 * only compiled into the unit-test binary (see tests/GNUmakefile), never into
 * the kernel image, keeping the kernel free of hosted libc behavior.
 */

#ifndef TWILIGHT_UNIT_TESTS
#error "ctype.c is part of the host unit-test harness only"
#endif

int isspace(int c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r';
}

int isdigit(int c) {
    return c >= '0' && c <= '9';
}

int isupper(int c) {
    return c >= 'A' && c <= 'Z';
}

int islower(int c) {
    return c >= 'a' && c <= 'z';
}

int isalpha(int c) {
    return isupper(c) || islower(c);
}

int isalnum(int c) {
    return isalpha(c) || isdigit(c);
}

int tolower(int c) {
    return isupper(c) ? c - 'A' + 'a' : c;
}

int toupper(int c) {
    return islower(c) ? c - 'a' + 'A' : c;
}

#endif /* TWILIGHT_KERNEL_INCLUDE_CTYPE_IMPL_H */
