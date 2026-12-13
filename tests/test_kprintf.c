/* SPDX-License-Identifier: MIT */
/*
 * Unit tests for the bounded kernel formatter (kernel/src/log/kprintf.c).
 *
 * Output is captured through the host serial stub, so these assertions exercise
 * the real formatting code path rather than a reimplementation.
 */
#include <stdint.h>

#include <log.h>
#include <serial.h>
#include <stdarg.h>
#include <types.h>

#include "serial_stub.h"
#include "test.h"

void test_kprintf_suite(void);

/*
 * Run the formatter into the capturing serial stub and return what it emitted.
 * A helper function (rather than a macro) keeps the format-string checks
 * meaningful and avoids comma-expression warnings.
 */
static const char *format_string(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    stub_serial_reset();
    kprintf_v(fmt, args);
    va_end(args);
    return stub_serial_buffer();
}

#define FORMAT(...) format_string(__VA_ARGS__)

static void test_plain_text(void) {
    CHECK_EQ_STR("hello world", FORMAT("hello world"));
    CHECK_EQ_STR("", FORMAT(""));
}

static void test_strings_and_chars(void) {
    CHECK_EQ_STR("abc", FORMAT("%s", "abc"));
    CHECK_EQ_STR("(null)", FORMAT("%s", (const char *)NULL));
    CHECK_EQ_STR("x", FORMAT("%c", 'x'));
    CHECK_EQ_STR("100%", FORMAT("100%%"));
}

static void test_signed_integers(void) {
    CHECK_EQ_STR("0", FORMAT("%d", 0));
    CHECK_EQ_STR("42", FORMAT("%d", 42));
    CHECK_EQ_STR("-42", FORMAT("%d", -42));
    CHECK_EQ_STR("-2147483648", FORMAT("%d", (int)(-2147483647 - 1)));
    CHECK_EQ_STR("2147483647", FORMAT("%d", (int)2147483647));
    CHECK_EQ_STR("-9223372036854775808", FORMAT("%lld", (long long)(-9223372036854775807LL - 1)));
    CHECK_EQ_STR("9223372036854775807", FORMAT("%lld", (long long)9223372036854775807LL));
    CHECK_EQ_STR("-7", FORMAT("%li", -7L));
}

static void test_unsigned_and_hex(void) {
    CHECK_EQ_STR("0", FORMAT("%u", 0u));
    CHECK_EQ_STR("4294967295", FORMAT("%u", UINT32_MAX));
    CHECK_EQ_STR("18446744073709551615", FORMAT("%llu", UINT64_MAX));
    CHECK_EQ_STR("0", FORMAT("%x", 0u));
    CHECK_EQ_STR("2a", FORMAT("%x", 42u));
    CHECK_EQ_STR("2A", FORMAT("%X", 42u));
    CHECK_EQ_STR("deadbeef", FORMAT("%x", 0xdeadbeefu));
    CHECK_EQ_STR("ffffffffffffffff", FORMAT("%llx", UINT64_MAX));
}

static void test_pointers(void) {
    CHECK_EQ_STR("0x0", FORMAT("%p", (void *)0));
    CHECK_EQ_STR("0x1234", FORMAT("%p", (void *)(uintptr_t)0x1234));
}

static void test_mixed(void) {
    CHECK_EQ_STR("cpu0: 64 MiB (100%)",
                 FORMAT("cpu%d: %u %s (%d%%)", 0, 64u, "MiB", 100));
}

static void test_unknown_conversion_is_verbatim(void) {
    /* A conversion the formatter does not implement is echoed, not dropped. */
    /* Unknown conversions are the formatter's documented behaviour. */
    const char *unsupported = "%q";
    CHECK_EQ_STR("%q", format_string(unsupported, 0));
}

static void test_newline_translation(void) {
    /* The UART path translates "\n" into CRLF; the stub mirrors that. */
    CHECK_EQ_STR("a\r\nb", FORMAT("a\nb"));
}

void test_kprintf_suite(void) {
    RUN_TEST(test_plain_text);
    RUN_TEST(test_strings_and_chars);
    RUN_TEST(test_signed_integers);
    RUN_TEST(test_unsigned_and_hex);
    RUN_TEST(test_pointers);
    RUN_TEST(test_mixed);
    RUN_TEST(test_unknown_conversion_is_verbatim);
    RUN_TEST(test_newline_translation);
}
