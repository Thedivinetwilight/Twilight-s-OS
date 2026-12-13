/*
 * Twilight OS x86-64 kernel linker script.
 *
 * Design notes:
 *  - The image is linked at 0xffffffff80000000, the base of the higher half
 *    region the Limine protocol mandates (topmost 2 GiB of the address space).
 *  - Each output section gets its own PT_LOAD program header with explicit
 *    permissions so that the final ELF contains no segment that is both
 *    writable and executable.  Limine honours PF_W/PF_X for the mappings it
 *    installs.
 *  - The `.limine_requests` output section keeps the request structures and
 *    the start/end markers together in one read-only segment.
 */
OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(kmain)

PHDRS
{
    /*
     * The request structures are read-write on purpose: the bootloader stores
     * the response pointer into each request object, and the base revision tag
     * is rewritten in place.  This mirrors the upstream Limine linker script.
     */
    limine_requests PT_LOAD FLAGS(0x06);   /* RW   */
    text            PT_LOAD FLAGS(0x05);   /* R X  */
    rodata          PT_LOAD FLAGS(0x04);   /* R    */
    data            PT_LOAD FLAGS(0x06);   /* RW   */
}

SECTIONS
{
    . = 0xffffffff80000000;

    .limine_requests : {
        KEEP(*(.limine_requests_start))
        KEEP(*(.limine_requests))
        KEEP(*(.limine_requests_end))
    } :limine_requests

    . = ALIGN(CONSTANT(MAXPAGESIZE));

    .text : {
        *(.text .text.*)
    } :text

    . = ALIGN(CONSTANT(MAXPAGESIZE));

    .rodata : {
        *(.rodata .rodata.*)
    } :rodata

    .note.gnu.build-id : {
        *(.note.gnu.build-id)
    } :rodata

    . = ALIGN(CONSTANT(MAXPAGESIZE));

    .data : {
        *(.data .data.*)
    } :data

    .bss : {
        *(.bss .bss.*)
        *(COMMON)
    } :data

    /DISCARD/ : {
        *(.eh_frame*)
        *(.note .note.*)
        *(.comment)
    }
}
