/*
 * sdloader_entry.S - Fixed 0x404F0000 entry vectors for the Q.MENU-only Flash SD-Loader.
 *
 * Vector 0 @ 0x404F0000 (qmenu_hook_trampoline):
 *   Target of 4-byte .data patch at 0x404D1FA4 (state 0x27 Q.MENU handler: 0x4004BCDF -> 0x404F0000).
 *
 * Vector 1 @ 0x404F0040 (qmenu_open_hook):
 *   Target of 4-byte rel32 call patch at 0x4004BC20 inside qmenu_open (`call 0x40020AF9, [], 0`).
 *   Executes original 0x40020AF9(4097), then arms a 100ms one-shot UI timer (#200 -> 0x40022EE0)
 *   so holding Q.MENU alone for 1.0s (10 ticks) opens Film Hook.
 */
    .section .vectors, "ax", @progbits
    .align 2

    .globl qmenu_hook_trampoline
qmenu_hook_trampoline:
    add     -24, SP
    mov     D0, (12, SP)
    mov     D1, (16, SP)
    mov     A0, (20, SP)
    call    sdloader_qmenu_hook, [], 0
    cmp     0, D0
    bne     .Lqm_consumed
    mov     (12, SP), D0
    mov     (16, SP), D1
    mov     (20, SP), A0
    add     24, SP
    jmp     gf1_qmenu_handler_orig       /* pass straight through to stock Q.MENU */
.Lqm_consumed:
    ret     [], 24                       /* SP += 24, PC = *(SP) -> FUN_4002223E */

    .org 0x40
    .globl qmenu_open_hook
qmenu_open_hook:
    add     -4, SP
    call    gf1_set_ui_mode_u16, [], 0
    call    sdloader_on_qmenu_open, [], 0
    ret     [], 4
