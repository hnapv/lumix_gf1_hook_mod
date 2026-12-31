/* gf1.ld - Links the permanent Flash SD-Loader into the GF1 free code cave (0x404F0000).
 * Flashed ONCE; loads A:\GF1HOOK.BIN from the SD card into RAM @ 0x7BD96200 on Q.MENU hold. */
OUTPUT_FORMAT("elf32-am33lin")
ENTRY(qmenu_hook_trampoline)
MEMORY
{
    CAVE (rx) : ORIGIN = 0x404F0000, LENGTH = 0x20000   /* 128 KB free cave */
}
SECTIONS
{
    .vectors 0x404F0000 : { KEEP(*(.vectors)) } > CAVE
    .text   : { *(.text*) }   > CAVE
    .rodata : { *(.rodata*) } > CAVE
    /* No .data/.bss in flash: loader keeps its state in RAM @ 0x7BD92000 */
    /DISCARD/ : { *(.data*) *(.bss*) *(COMMON) }
}
INCLUDE platform_syms.ld
