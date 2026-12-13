/* SPDX-License-Identifier: MIT */
/*
 * Twilight OS unit-test entry point.
 */
#include <stdio.h>

#include "test.h"

int g_tests_run;
int g_tests_failed;

void test_kprintf_suite(void);
void test_memory_suite(void);
void test_boot_protocol_suite(void);

int main(void) {
    printf("Twilight OS 0.0.1 host unit tests\n");
    printf("==================================\n");

    test_kprintf_suite();
    test_memory_suite();
    test_boot_protocol_suite();

    printf("==================================\n");
    printf("%d checks, %d failure(s)\n", g_tests_run, g_tests_failed);

    if (g_tests_failed != 0) {
        printf("RESULT: FAIL\n");
        return 1;
    }

    printf("RESULT: PASS\n");
    return 0;
}
