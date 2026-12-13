/* SPDX-License-Identifier: MIT */
#include <limine.h>
#include <log.h>
#include <mm.h>
#include <types.h>

const char *memory_type_name(uint64_t type) {
    switch (type) {
    case LIMINE_MEMMAP_USABLE:
        return "usable";
    case LIMINE_MEMMAP_RESERVED:
        return "reserved";
    case LIMINE_MEMMAP_ACPI_RECLAIMABLE:
        return "acpi-reclaimable";
    case LIMINE_MEMMAP_ACPI_NVS:
        return "acpi-nvs";
    case LIMINE_MEMMAP_BAD_MEMORY:
        return "bad-memory";
    case LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE:
        return "bootloader-reclaimable";
    case LIMINE_MEMMAP_EXECUTABLE_AND_MODULES:
        return "executable-and-modules";
    case LIMINE_MEMMAP_FRAMEBUFFER:
        return "framebuffer";
    case LIMINE_MEMMAP_RESERVED_MAPPED:
        return "reserved-mapped";
    default:
        return "unknown";
    }
}

bool memory_summary(const boot_info_t *info, memory_summary_t *out) {
    if (info == NULL || out == NULL) {
        return false;
    }
    if (!info->memory_map_present || info->memory_map_entries == NULL) {
        return false;
    }

    *out = (memory_summary_t){0};

    for (uint64_t i = 0; i < info->memory_map_entry_count; i++) {
        const struct limine_memmap_entry *entry = info->memory_map_entries[i];

        /*
         * Guard against overflow when summing: drop entries whose base+length
         * wraps the 64-bit space.  The validator already rejected zero-length
         * entries, but a wrapping entry is still possible from a hostile or
         * broken bootloader.
         */
        if (entry->base + entry->length < entry->base) {
            log_warn("memory map entry %llu wraps address space; ignored",
                     (unsigned long long)i);
            continue;
        }

        uint64_t end = entry->base + entry->length;
        if (end > out->highest_address) {
            out->highest_address = end;
        }

        if (entry->type == LIMINE_MEMMAP_USABLE) {
            if (out->usable_bytes + entry->length < out->usable_bytes) {
                log_warn("usable memory total overflowed; entry %llu ignored",
                         (unsigned long long)i);
                continue;
            }
            out->usable_bytes += entry->length;
            out->usable_regions++;
            if (end > out->highest_usable_end) {
                out->highest_usable_end = end;
            }
        } else if (entry->type == LIMINE_MEMMAP_FRAMEBUFFER) {
            out->framebuffer_bytes += entry->length;
        }

        log_info("memmap[%llu] base=%p length=%p type=%s",
                 (unsigned long long)i,
                 (void *)(uintptr_t)entry->base,
                 (void *)(uintptr_t)entry->length,
                 memory_type_name(entry->type));
    }

    return out->usable_regions > 0;
}
