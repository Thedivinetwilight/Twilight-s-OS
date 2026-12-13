/* SPDX-License-Identifier: MIT */
/*
 * Twilight OS kernel entry point (x86-64, Limine boot protocol).
 */
#include <boot_protocol.h>
#include <io.h>
#include <log.h>
#include <mm.h>
#include <serial.h>
#include <types.h>

#define TWILIGHT_VERSION "0.0.1"
#define TWILIGHT_CODENAME "First Light"

/*
 * Build-time fault injection for the boot-failure path.
 *
 * When TWILIGHT_TEST_INVALID_BOOT_INFO is defined the kernel refuses to accept
 * the bootloader's memory map, which is exactly what happens on a bootloader
 * that violates the protocol.  The negative boot test (tools/run_qemu.py
 * --expect-failure) builds one image this way and asserts that the kernel
 * reports a clean failure and halts instead of touching memory.
 */
#ifdef TWILIGHT_TEST_INVALID_BOOT_INFO
static bool self_test_reject_boot_info(void) {
    log_error("self-test: rejecting bootloader memory map on purpose");
    return false;
}
#endif

/*
 * Kernel entry point, called by the Limine bootloader.  Declared here (and
 * exported in the symbol table) because the linker script names it as the ELF
 * entry symbol and -Wmissing-prototypes requires a visible declaration.
 */
void kmain(void);

static const char *firmware_type_name(uint64_t type) {
    switch (type) {
    case 0:
        return "x86 BIOS";
    case 1:
        return "EFI32";
    case 2:
        return "EFI64";
    case 3:
        return "SBI";
    default:
        return "unknown";
    }
}

static void print_banner(const boot_info_t *info, const memory_summary_t *memory) {
    kprintf("\n");
    kprintf("==========================================================\n");
    kprintf("  TWILIGHT OS %s (%s)\n", TWILIGHT_VERSION, TWILIGHT_CODENAME);
    kprintf("  x86-64 | UEFI | Limine boot protocol (base revision 6)\n");
    kprintf("==========================================================\n");

    kprintf("  bootloader : %s %s\n",
            info->bootloader_name != NULL ? info->bootloader_name : "<unknown>",
            info->bootloader_version != NULL ? info->bootloader_version : "");

    if (info->firmware_type_known) {
        kprintf("  firmware   : %s\n", firmware_type_name(info->firmware_type));
    } else {
        kprintf("  firmware   : <unreported>\n");
    }

    if (info->hhdm_known) {
        kprintf("  hhdm       : %p\n", (void *)(uintptr_t)info->hhdm_offset);
    } else {
        kprintf("  hhdm       : <unreported>\n");
    }

    kprintf("  memmap     : %llu entries, %llu usable regions\n",
            (unsigned long long)info->memory_map_entry_count,
            (unsigned long long)memory->usable_regions);
    kprintf("  usable RAM : %llu MiB across %llu regions (top of RAM %llu MiB)\n",
            (unsigned long long)(memory->usable_bytes / (1024u * 1024u)),
            (unsigned long long)memory->usable_regions,
            (unsigned long long)(memory->highest_usable_end / (1024u * 1024u)));

    if (info->framebuffer_present) {
        kprintf("  framebuffer: %ux%u %u bpp (reserved for milestone 2)\n",
                (unsigned)info->framebuffer.width,
                (unsigned)info->framebuffer.height,
                (unsigned)info->framebuffer.bpp);
    } else {
        kprintf("  framebuffer: none\n");
    }

    kprintf("----------------------------------------------------------\n");
    kprintf("  serial console initialised\n");
    kprintf("  boot information validated\n");
    kprintf("  memory map retrieved\n");
    kprintf("  TWILIGHT OS %s: BOOT OK\n", TWILIGHT_VERSION);
    kprintf("----------------------------------------------------------\n");
}

static TWILIGHT_NORETURN void boot_failure(const char *reason) {
    /*
     * Invalid boot information must never be acted upon.  Report the reason on
     * the console and stop the CPU through the kernel's single fatal path.
     */
    panic("kmain", 0, "boot information validation failed: %s", reason);
}

/*
 * Entry point.
 *
 * Limine calls this with the stack already established, interrupts disabled and
 * paging active; the kernel image is mapped at 0xffffffff80000000.
 *
 * Ordering matters: the UART must come up before anything can report a failure,
 * so serial_init() runs first and is deliberately independent of the boot
 * protocol.  Only then is the bootloader information validated.
 */
void kmain(void) {
    if (!serial_init(SERIAL_COM1)) {
        /*
         * No usable console: there is nowhere to explain the failure.  Halt
         * rather than triple-fault.
         */
        cpu_halt_forever();
    }

    log_init();

    kprintf("\n[BOOT  ] Twilight OS %s kernel entry reached\n", TWILIGHT_VERSION);
    kprintf("[BOOT  ] serial console online (COM1, 115200 8N1)\n");

    boot_info_t info;
    if (!boot_protocol_init(&info)) {
        boot_failure("bootloader information rejected by boot_protocol_init");
    }

#ifdef TWILIGHT_TEST_INVALID_BOOT_INFO
    if (!self_test_reject_boot_info()) {
        boot_failure("self-test: boot information rejected");
    }
#endif

    memory_summary_t memory;
    if (!memory_summary(&info, &memory)) {
        log_error("memory map does not contain usable physical memory");
        boot_failure("memory map contains no usable RAM");
    }

    print_banner(&info, &memory);

    kprintf("[BOOT  ] entering idle loop; interrupts remain disabled\n");

    cpu_halt_forever();
}
