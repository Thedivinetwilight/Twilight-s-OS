/* SPDX-License-Identifier: MIT */
/*
 * Host unit-test harness.
 *
 * A deliberately small assertion framework: no external dependency, no dynamic
 * allocation, and a non-zero exit status on the first failing test so that
 * `make test` failures propagate to CI.
 */
#ifndef TWILIGHT_TESTS_TEST_H
#define TWILIGHT_TESTS_TEST_H

#include <stdio.h>

/*
 * These counters are defined once in test_main.c: a `static` definition in a
 * header gives every translation unit its own copy, which would silently make
 * the final total always read zero.
 */
extern int g_tests_run;
extern int g_tests_failed;

#define CHECK(condition)                                                      \
    do {                                                                      \
        g_tests_run++;                                                        \
        if (!(condition)) {                                                   \
            printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);     \
            g_tests_failed++;                                                 \
        }                                                                     \
    } while (0)

#define CHECK_EQ_INT(expected, actual)                                        \
    do {                                                                      \
        long long e_ = (long long)(expected);                                 \
        long long a_ = (long long)(actual);                                   \
        g_tests_run++;                                                        \
        if (e_ != a_) {                                                       \
            printf("  FAIL %s:%d: expected %lld, got %lld\n",                 \
                   __FILE__, __LINE__, e_, a_);                               \
            g_tests_failed++;                                                 \
        }                                                                     \
    } while (0)

#define CHECK_EQ_STR(expected, actual)                                        \
    do {                                                                      \
        const char *e_ = (expected);                                          \
        const char *a_ = (actual);                                            \
        g_tests_run++;                                                        \
        if ((e_ == NULL) != (a_ == NULL) ||                                   \
            (e_ != NULL && a_ != NULL && __builtin_strcmp(e_, a_) != 0)) {     \
            printf("  FAIL %s:%d: expected \"%s\", got \"%s\"\n",             \
                   __FILE__, __LINE__, e_ ? e_ : "(null)", a_ ? a_ : "(null)");\
            g_tests_failed++;                                                 \
        }                                                                     \
    } while (0)

#define RUN_TEST(fn)                                                          \
    do {                                                                      \
        printf("[ TEST ] %s\n", #fn);                                         \
        fn();                                                                 \
    } while (0)

#endif /* TWILIGHT_TESTS_TEST_H */
