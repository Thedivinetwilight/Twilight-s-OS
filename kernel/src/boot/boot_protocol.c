/* SPDX-License-Identifier: MIT */
#include <boot_protocol.h>
#include <limine.h>
#include <log.h>
#include <types.h>

/*
 * Limine request objects.
 *
 * The bootloader searches the loaded image for these structures, so they must
 * survive in the final binary even though the kernel only reads them.  They are
 * therefore `volatile` and marked `used`, and are placed between the documented
 * start/end markers in the `.limine_requests` output section, which the linker
 * script keeps (KEEP) and gives its own read-only program header.
 *
 * Base revision 6 is the newest revision documented by the protocol spec and is
 * the revision Limine 12.x supports; see boot_protocol_init() for the runtime
 * verification that the bootloader honoured it.
 */
__attribute__((used, section(".limine_requests")))
static volatile uint64_t g_base_revision[] = LIMINE_BASE_REVISION(6);

__attribute__((used, section(".limine_requests")))
static volatile struct limine_bootloader_info_request g_bootloader_info_request = {
    .id = LIMINE_BOOTLOADER_INFO_REQUEST_ID,
    .revision = 0,
    .response = NULL,
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_firmware_type_request g_firmware_type_request = {
    .id = LIMINE_FIRMWARE_TYPE_REQUEST_ID,
    .revision = 0,
    .response = NULL,
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_hhdm_request g_hhdm_request = {
    .id = LIMINE_HHDM_REQUEST_ID,
    .revision = 0,
    .response = NULL,
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_memmap_request g_memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID,
    .revision = 0,
    .response = NULL,
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request g_framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0,
    .response = NULL,
};

__attribute__((used, section(".limine_requests_start")))
static volatile uint64_t g_requests_start_marker[] = LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t g_requests_end_marker[] = LIMINE_REQUESTS_END_MARKER;

static boot_info_t g_boot_info;
static bool g_boot_info_valid = false;

const boot_info_t *boot_info(void) {
    return g_boot_info_valid ? &g_boot_info : NULL;
}

/*
 * Translate a bootloader-provided physical address into a kernel-accessible
 * virtual address.
 *
 * Depending on the base revision the protocol may hand back pointers that are
 * either HHDM-virtual or physical.  The kernel itself lives at
 * 0xffffffff80000000 (far above the HHDM, which starts at
 * 0xffff800000000000), so any pointer below the higher-half boundary is
 * physical and must be offset into the direct map.  This is required because
 * base revision 3 or greater drops the unconditional identity map of the low
 * 4 GiB; using a raw physical pointer would fault.
 */
static const void *phys_to_kernel(const void *ptr, uint64_t hhdm_offset) {
    uintptr_t value = (uintptr_t)ptr;
    if (ptr == NULL) {
        return NULL;
    }
    if (value >= 0xffff800000000000ull) {
        return ptr;
    }
    return (const void *)(value + hhdm_offset);
}

static bool validate_memory_map(const boot_info_t *info) {
    if (!info->memory_map_present) {
        log_error("Limine did not supply a memory map response");
        return false;
    }
    if (info->memory_map_entry_count == 0) {
        log_error("Limine memory map is empty");
        return false;
    }
    if (info->memory_map_entries == NULL) {
        log_error("Limine memory map entry array is NULL");
        return false;
    }

    /*
     * A memory map is only useful if it actually describes the region the
     * kernel itself was loaded into.  Limine reports that as
     * LIMINE_MEMMAP_EXECUTABLE_AND_MODULES; require at least one such entry.
     */
    bool found_executable_region = false;
    for (uint64_t i = 0; i < info->memory_map_entry_count; i++) {
        const struct limine_memmap_entry *entry = info->memory_map_entries[i];
        if (entry == NULL) {
            log_error("Limine memory map entry %llu is NULL", (unsigned long long)i);
            return false;
        }
        if (entry->length == 0) {
            log_error("Limine memory map entry %llu has zero length", (unsigned long long)i);
            return false;
        }
        if (entry->type == LIMINE_MEMMAP_EXECUTABLE_AND_MODULES) {
            found_executable_region = true;
        }
    }

    if (!found_executable_region) {
        log_error("Limine memory map contains no executable/module region");
        return false;
    }

    return true;
}

bool boot_protocol_init(boot_info_t *out) {
    if (out == NULL) {
        return false;
    }

    *out = (boot_info_t){0};

    /*
     * The bootloader rewrites the third element of the base revision tag to 0
     * only when it understands the requested revision.  If it is still 6, the
     * bootloader is older than the kernel expects and the protocol guarantees
     * this kernel relies on (notably the HHDM pointer semantics) may not hold.
     */
    if (!LIMINE_BASE_REVISION_SUPPORTED(g_base_revision)) {
        log_error("bootloader does not support Limine base revision 6 "
                  "(got '%llu')",
                  (unsigned long long)g_base_revision[2]);
        return false;
    }
    out->base_revision_supported = true;
    log_info("Limine base revision 6 accepted by bootloader");

    if (LIMINE_LOADED_BASE_REVISION_VALID(g_base_revision)) {
        log_info("registered base revision: %llu",
                 (unsigned long long)LIMINE_LOADED_BASE_REVISION(g_base_revision));
    }

    /* Bootloader identity (diagnostic only). */
    if (g_bootloader_info_request.response != NULL) {
        out->bootloader_name = g_bootloader_info_request.response->name;
        out->bootloader_version = g_bootloader_info_request.response->version;
        log_info("bootloader: %s %s",
                 out->bootloader_name != NULL ? out->bootloader_name : "<unknown>",
                 out->bootloader_version != NULL ? out->bootloader_version : "");
    } else {
        log_warn("bootloader information response missing");
    }

    /* Firmware type: must be 64-bit UEFI for this task's target. */
    if (g_firmware_type_request.response != NULL) {
        out->firmware_type = g_firmware_type_request.response->firmware_type;
        out->firmware_type_known = true;
        log_info("firmware type: %llu", (unsigned long long)out->firmware_type);
        if (out->firmware_type != LIMINE_FIRMWARE_TYPE_EFI64) {
            log_warn("expected 64-bit UEFI firmware (type 2); continuing");
        }
    } else {
        log_warn("firmware type response missing");
    }

    /* Higher-half direct map. */
    if (g_hhdm_request.response != NULL) {
        out->hhdm_offset = g_hhdm_request.response->offset;
        out->hhdm_known = true;
        log_info("HHDM offset: %p", (void *)(uintptr_t)out->hhdm_offset);
    } else {
        log_warn("HHDM response missing; bootloader pointers used as-is");
    }

    /* Memory map. */
    if (g_memmap_request.response != NULL) {
        out->memory_map_present = true;
        out->memory_map_entry_count = g_memmap_request.response->entry_count;
        out->memory_map_entries =
            (struct limine_memmap_entry *const *)g_memmap_request.response->entries;
    }
    if (!validate_memory_map(out)) {
        return false;
    }
    log_info("memory map: %llu entries",
             (unsigned long long)out->memory_map_entry_count);

    /* Framebuffer (optional; required later for the console, not at 0.0.1). */
    if (g_framebuffer_request.response != NULL &&
        g_framebuffer_request.response->framebuffer_count > 0) {
        const struct limine_framebuffer *fb = g_framebuffer_request.response->framebuffers[0];
        out->framebuffer_present = true;
        out->framebuffer = (struct twilight_framebuffer_info){
            .address = fb->address,
            .width = fb->width,
            .height = fb->height,
            .pitch = fb->pitch,
            .bpp = fb->bpp,
            .memory_model = fb->memory_model,
            .red_mask_size = fb->red_mask_size,
            .red_mask_shift = fb->red_mask_shift,
            .green_mask_size = fb->green_mask_size,
            .green_mask_shift = fb->green_mask_shift,
            .blue_mask_size = fb->blue_mask_size,
            .blue_mask_shift = fb->blue_mask_shift,
        };
        log_info("framebuffer: %ux%u %u bpp (%s)",
                 (unsigned)out->framebuffer.width,
                 (unsigned)out->framebuffer.height,
                 (unsigned)out->framebuffer.bpp,
                 out->framebuffer.memory_model == LIMINE_FRAMEBUFFER_RGB ? "RGB" : "indexed");
        if (fb->address != NULL) {
            /* Resolve through the HHDM now so the address is usable later. */
            out->framebuffer.address = (void *)phys_to_kernel(fb->address, out->hhdm_offset);
        }
    } else {
        log_warn("no framebuffer response; text console unavailable");
    }

    g_boot_info = *out;
    g_boot_info_valid = true;
    return true;
}
