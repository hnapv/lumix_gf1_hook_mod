/* gf1_hook.ld - Links SD-resident GF1HOOK.BIN payload to execute directly in RAM @ 0x7BD96220.
 * Loaded on demand from A:\GF1HOOK.BIN by the tiny Flash SD-Loader (no re-flashing needed). */
OUTPUT_FORMAT("elf32-am33lin")
ENTRY(hook_entry)
MEMORY
{
    HOOK_RAM (rwx) : ORIGIN = 0x7BD96220, LENGTH = 0x55E0  /* 21,984 B (ends @ 0x7BD9B800) */
}
SECTIONS
{
    .entry 0x7BD96220 : { KEEP(*(.entry)) } > HOOK_RAM
    .text   : { *(.text*) }   > HOOK_RAM
    .rodata : { *(.rodata*) } > HOOK_RAM
    .data   : { *(.data*) }   > HOOK_RAM
    .bss (NOLOAD) : { *(.bss*) *(COMMON) } > HOOK_RAM
}
INCLUDE platform_syms.ld
