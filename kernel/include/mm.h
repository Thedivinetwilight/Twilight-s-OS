/* SPDX-License-Identifier: MIT */
/*
 * Physical memory accounting derived from the Limine memory map.
 *
 * At 0.0.1 this module only classifies and totals the boot memory map; it does
 * not hand out allocations.  A real physical allocator (PMM) is the stated next
 * milestone and will build on these helpers.
 */
#ifndef TWILIGHT_KERNEL_INCLUDE_MM_H
#define TWILIGHT_KERNEL_INCLUDE_MM_H

#include <boot_protocol.h>
#include <types.h>

typedef struct {
    uint64_t usable_bytes;        /* sum of LIMINE_MEMMAP_USABLE lengths */
    uint64_t usable_regions;      /* number of usable regions */
    uint64_t framebuffer_bytes;
    uint64_t highest_usable_end;  /* highest end address of any usable region */
    uint64_t highest_address;     /* highest end address of any region (incl. MMIO) */
} memory_summary_t;

/* Classify the boot memory map and log a summary.  False if unusable. */
TWILIGHT_NODISCARD bool memory_summary(const boot_info_t *info, memory_summary_t *out);

/* Human-readable name for a LIMINE_MEMMAP_* type. */
const char *memory_type_name(uint64_t type);

#endif /* TWILIGHT_KERNEL_INCLUDE_MM_H */
