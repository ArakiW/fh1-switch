/* nso.ld - minimal linker script for the deko3d GPU plugin
 *
 * elf2nso requires the input ELF to have three loadable program
 * headers (PT_LOAD): text, rodata, data. AArch64 ld -shared by
 * default merges .rodata into the .text PT_LOAD, producing only
 * two. We declare the three explicitly via PHDRS.
 */
PHDRS
{
    text    PT_LOAD FLAGS(5);  /* PF_R | PF_X */
    rodata  PT_LOAD FLAGS(4);  /* PF_R */
    data    PT_LOAD FLAGS(6);  /* PF_R | PF_W */
}

SECTIONS
{
    . = 0x1000;
    .text : { *(.text .text.*) } :text

    . = ALIGN(0x1000);
    .rodata : { *(.rodata .rodata.*) } :rodata

    . = ALIGN(0x1000);
    .data : { *(.data .data.*) } :data
    .bss  : { *(.bss  .bss.*)  *(.common) } :data
}
