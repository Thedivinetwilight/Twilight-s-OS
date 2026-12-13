/* SPDX-License-Identifier: MIT */
/*
 * Limine boot protocol integration.
 *
 * Protocol definitions are taken verbatim from the upstream header
 * `limine.h` (limine-protocol repository, vendored at
 * kernel/include/limine.h) rather than being hand-written.  This file only
 * declares the request objects the kernel publishes and the accessors used
 * after handoff.
 *
 * Reference: https://github.com/limine-bootloader/limine-protocol
 */
#ifndef TWILIGHT_KERNEL_INCLUDE_BOOT_PROTOCOL_H
#define TWILIGHT_KERNEL_INCLUDE_BOOT_PROTOCOL_H

#include <types.h>

/*
 * The Limine protocol structures are defined by the vendored upstream header
 * <limine.h>, which is only included by the translation units that actually
 * publish requests (src/boot/boot_protocol.c).  Here they are opaque, so that
 * including this header does not drag the bootloader header's <stdint.h>
 * dependency into every kernel file.
 */
struct limine_memmap_response;
struct limine_memmap_entry;
struct limine_framebuffer;

/* The subset of the framebuffer description the kernel reads.  The layout is
 * dictated by the Limine protocol (limine.h); this mirror is kept deliberately
 * limited to the leading, revision-independent fields. */
struct twilight_framebuffer_info {
    void *address;
    uint64_t width;
    uint64_t height;
    uint64_t pitch;
    uint16_t bpp;
    uint8_t memory_model;
    uint8_t red_mask_size;
    uint8_t red_mask_shift;
    uint8_t green_mask_size;
    uint8_t green_mask_shift;
    uint8_t blue_mask_size;
    uint8_t blue_mask_shift;
};

/*
 * The set of Limine requests and their responses, plus the derived values the
 * rest of the kernel needs.  Populated exactly once by boot_protocol_init().
 */
typedef struct {
    bool base_revision_supported;

    const char *bootloader_name;
    const char *bootloader_version;
    uint64_t firmware_type;
    bool firmware_type_known;

    uint64_t hhdm_offset;
    bool hhdm_known;

    bool memory_map_present;
    uint64_t memory_map_entry_count;
    struct limine_memmap_entry *const *memory_map_entries;

    bool framebuffer_present;
    struct twilight_framebuffer_info framebuffer;
} boot_info_t;

/*
 * Validate the Limine base revision and query the boot services this kernel
 * depends on.  Returns false (having logged the reason) if the bootloader is
 * unacceptable; the caller must then halt.
 */
TWILIGHT_NODISCARD bool boot_protocol_init(boot_info_t *out);

/* Convenience accessor to the validated information; NULL before init. */
const boot_info_t *boot_info(void);

#endif /* TWILIGHT_KERNEL_INCLUDE_BOOT_PROTOCOL_H */
