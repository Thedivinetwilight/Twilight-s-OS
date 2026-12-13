/* SPDX-License-Identifier: MIT */
/*
 * Unit tests for memory-map classification (kernel/src/mm/memory.c).
 *
 * The Limine request objects are private to boot_protocol.c, so the tests build
 * a boot_info_t directly, exactly as boot_protocol_init() would leave it.
 */
#include <boot_protocol.h>
#include <limine.h>
#include <mm.h>
#include <types.h>

#include "test.h"

void test_memory_suite(void);

static struct limine_memmap_entry g_entries[8];
static struct limine_memmap_entry *g_entry_ptrs[8];

static boot_info_t make_info(uint64_t count) {
    boot_info_t info;
    __builtin_memset(&info, 0, sizeof(info));
    info.memory_map_present = true;
    info.memory_map_entry_count = count;
    info.memory_map_entries = g_entry_ptrs;
    for (uint64_t i = 0; i < count; i++) {
        g_entry_ptrs[i] = &g_entries[i];
    }
    return info;
}

static void set_entry(uint64_t index, uint64_t base, uint64_t length, uint64_t type) {
    g_entries[index].base = base;
    g_entries[index].length = length;
    g_entries[index].type = type;
}

static void test_type_names(void) {
    CHECK_EQ_STR("usable", memory_type_name(LIMINE_MEMMAP_USABLE));
    CHECK_EQ_STR("reserved", memory_type_name(LIMINE_MEMMAP_RESERVED));
    CHECK_EQ_STR("bootloader-reclaimable",
                 memory_type_name(LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE));
    CHECK_EQ_STR("executable-and-modules",
                 memory_type_name(LIMINE_MEMMAP_EXECUTABLE_AND_MODULES));
    CHECK_EQ_STR("framebuffer", memory_type_name(LIMINE_MEMMAP_FRAMEBUFFER));
    CHECK_EQ_STR("unknown", memory_type_name(9999));
}

static void test_summary_totals(void) {
    boot_info_t info = make_info(4);
    set_entry(0, 0x00000000, 0x0009F000, LIMINE_MEMMAP_USABLE);
    set_entry(1, 0x00100000, 0x0FF00000, LIMINE_MEMMAP_USABLE);
    set_entry(2, 0x80000000, 0x00800000, LIMINE_MEMMAP_FRAMEBUFFER);
    set_entry(3, 0xFEE00000, 0x00100000, LIMINE_MEMMAP_RESERVED);

    memory_summary_t summary;
    CHECK(memory_summary(&info, &summary));
    CHECK_EQ_INT(2, summary.usable_regions);
    CHECK_EQ_INT(0x0009F000ull + 0x0FF00000ull, summary.usable_bytes);
    CHECK_EQ_INT(0x00800000ull, summary.framebuffer_bytes);
    /* The highest usable end must ignore the much higher reserved MMIO hole. */
    CHECK_EQ_INT(0x10000000ull, summary.highest_usable_end);
    CHECK_EQ_INT(0xFEF00000ull, summary.highest_address);
}

static void test_no_usable_memory_fails(void) {
    boot_info_t info = make_info(2);
    set_entry(0, 0x1000, 0x1000, LIMINE_MEMMAP_RESERVED);
    set_entry(1, 0x80000000, 0x1000, LIMINE_MEMMAP_FRAMEBUFFER);

    memory_summary_t summary;
    CHECK(!memory_summary(&info, &summary));
}

static void test_null_inputs(void) {
    memory_summary_t summary;
    boot_info_t info = make_info(1);
    set_entry(0, 0, 0x1000, LIMINE_MEMMAP_USABLE);

    CHECK(!memory_summary(NULL, &summary));
    CHECK(!memory_summary(&info, NULL));

    boot_info_t missing = info;
    missing.memory_map_present = false;
    CHECK(!memory_summary(&missing, &summary));

    boot_info_t null_entries = info;
    null_entries.memory_map_entries = NULL;
    CHECK(!memory_summary(&null_entries, &summary));
}

static void test_wrapping_entry_is_skipped(void) {
    boot_info_t info = make_info(3);
    set_entry(0, 0x0, 0x1000, LIMINE_MEMMAP_USABLE);
    /* base + length wraps the 64-bit space and must not be trusted. */
    set_entry(1, 0xFFFFFFFFFFFFF000ull, 0x2000, LIMINE_MEMMAP_USABLE);
    set_entry(2, 0x8000, 0x1000, LIMINE_MEMMAP_USABLE);

    memory_summary_t summary;
    CHECK(memory_summary(&info, &summary));
    CHECK_EQ_INT(2, summary.usable_regions);          /* wrapping entry dropped */
    CHECK_EQ_INT(0x2000ull, summary.usable_bytes);
}

void test_memory_suite(void) {
    RUN_TEST(test_type_names);
    RUN_TEST(test_summary_totals);
    RUN_TEST(test_no_usable_memory_fails);
    RUN_TEST(test_null_inputs);
    RUN_TEST(test_wrapping_entry_is_skipped);
}
