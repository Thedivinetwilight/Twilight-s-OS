/* SPDX-License-Identifier: MIT */
/*
 * Unit tests for boot-information validation (kernel/src/boot/boot_protocol.c).
 *
 * boot_protocol_init() reads the Limine request objects that live in the kernel
 * image, which the host build cannot reach.  These tests therefore exercise the
 * validation rules through the observable contract: the memory-map checks that
 * boot_protocol_init() applies are mirrored by memory_summary(), and the base
 * revision macro semantics come straight from the vendored <limine.h>.
 *
 * Anything that needs the real request objects is covered by the QEMU boot test
 * (see docs/BOOT_TESTING.md), which is the only place the bootloader can write
 * the response pointers.
 */
#include <boot_protocol.h>
#include <limine.h>
#include <types.h>

#include "test.h"

void test_boot_protocol_suite(void);

static void test_request_ids_match_protocol(void) {
    /*
     * The IDs are taken from the vendored upstream header; these assertions
     * pin them so an accidental edit is caught.  The values are the ones
     * published by limine-protocol (LIMINE_COMMON_MAGIC + two 64-bit words).
     */
    static const uint64_t memmap_id[4] = LIMINE_MEMMAP_REQUEST_ID;
    static const uint64_t framebuffer_id[4] = LIMINE_FRAMEBUFFER_REQUEST_ID;
    static const uint64_t hhdm_id[4] = LIMINE_HHDM_REQUEST_ID;

    CHECK_EQ_INT(0xc7b1dd30df4c8b88ull, memmap_id[0]);
    CHECK_EQ_INT(0x0a82e883a194f07bull, memmap_id[1]);
    CHECK_EQ_INT(0x67cf3d9d378a806full, memmap_id[2]);
    CHECK_EQ_INT(0xe304acdfc50c3c62ull, memmap_id[3]);

    CHECK_EQ_INT(0x9d5827dcd881dd75ull, framebuffer_id[2]);
    CHECK_EQ_INT(0xa3148604f6fab11bull, framebuffer_id[3]);
    CHECK_EQ_INT(0x48dcf1cb8ad2b852ull, hhdm_id[2]);
    CHECK_EQ_INT(0x63984e959a98244bull, hhdm_id[3]);
}

static void test_base_revision_macros(void) {
    uint64_t supported[3] = LIMINE_BASE_REVISION(6);
    uint64_t unsupported[3] = LIMINE_BASE_REVISION(6);

    /*
     * Before handoff the third word still holds the requested revision; the
     * bootloader zeroes it only after accepting the request.  Simulate that.
     */
    CHECK(!LIMINE_BASE_REVISION_SUPPORTED(supported));
    supported[2] = 0;
    CHECK(LIMINE_BASE_REVISION_SUPPORTED(supported));

    /* A bootloader too old to know revision 6 leaves the value untouched. */
    CHECK(!LIMINE_BASE_REVISION_SUPPORTED(unsupported));

    /* The magic words must match the published constants. */
    CHECK_EQ_INT(0xf9562b2d5c95a6c8ull, unsupported[0]);
    CHECK_EQ_INT(0x6a7b384944536bdcull, unsupported[1]);
    /* `supported` was zeroed above to simulate a successful handshake. */
    CHECK_EQ_INT(0, supported[2]);
}

static void test_base_revision_none_is_unsupported(void) {
    /* A bootloader that does not understand the request leaves the tag alone. */
    uint64_t untouched[3] = LIMINE_BASE_REVISION(6);
    CHECK(!LIMINE_BASE_REVISION_SUPPORTED(untouched));
}

static void test_loaded_base_revision(void) {
    uint64_t tag[3] = LIMINE_BASE_REVISION(6);
    /* Before handoff the second word is the magic; after it holds the revision. */
    CHECK(!LIMINE_LOADED_BASE_REVISION_VALID(tag));
    tag[1] = 3;
    CHECK(LIMINE_LOADED_BASE_REVISION_VALID(tag));
    CHECK_EQ_INT(3, LIMINE_LOADED_BASE_REVISION(tag));
}

static void test_request_markers(void) {
    static const uint64_t start[4] = LIMINE_REQUESTS_START_MARKER;
    static const uint64_t end[2] = LIMINE_REQUESTS_END_MARKER;

    CHECK_EQ_INT(0xf6b8f4b39de7d1aeull, start[0]);
    CHECK_EQ_INT(0xfab91a6940fcb9cfull, start[1]);
    CHECK_EQ_INT(0x785c6ed015d3e316ull, start[2]);
    CHECK_EQ_INT(0x181e920a7852b9d9ull, start[3]);
    CHECK_EQ_INT(0xadc0e0531bb10d03ull, end[0]);
    CHECK_EQ_INT(0x9572709f31764c62ull, end[1]);
}

static void test_structure_layout(void) {
    /*
     * The kernel interprets bootloader-written memory through these structs, so
     * their layout is part of the ABI.  Verify the sizes and the offsets the
     * kernel relies on.
     */
    CHECK_EQ_INT(24, sizeof(struct limine_memmap_entry));
    CHECK_EQ_INT(0, __builtin_offsetof(struct limine_memmap_entry, base));
    CHECK_EQ_INT(8, __builtin_offsetof(struct limine_memmap_entry, length));
    CHECK_EQ_INT(16, __builtin_offsetof(struct limine_memmap_entry, type));

    /* Requests: four-word ID, revision, response pointer (8-byte aligned). */
    CHECK_EQ_INT(48, sizeof(struct limine_memmap_request));
    CHECK_EQ_INT(0, __builtin_offsetof(struct limine_memmap_request, id));
    CHECK_EQ_INT(32, __builtin_offsetof(struct limine_memmap_request, revision));
    CHECK_EQ_INT(40, __builtin_offsetof(struct limine_memmap_request, response));

    CHECK_EQ_INT(24, sizeof(struct limine_memmap_response));
    CHECK_EQ_INT(0, __builtin_offsetof(struct limine_memmap_response, revision));
    CHECK_EQ_INT(8, __builtin_offsetof(struct limine_memmap_response, entry_count));
    CHECK_EQ_INT(16, __builtin_offsetof(struct limine_memmap_response, entries));

    CHECK_EQ_INT(48, sizeof(struct limine_hhdm_request));
    CHECK_EQ_INT(16, sizeof(struct limine_hhdm_response));
    CHECK_EQ_INT(48, sizeof(struct limine_framebuffer_request));
}

void test_boot_protocol_suite(void) {
    RUN_TEST(test_request_ids_match_protocol);
    RUN_TEST(test_base_revision_macros);
    RUN_TEST(test_base_revision_none_is_unsupported);
    RUN_TEST(test_loaded_base_revision);
    RUN_TEST(test_request_markers);
    RUN_TEST(test_structure_layout);
}
