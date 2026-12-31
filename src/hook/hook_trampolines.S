/*
 * hook_trampolines.S - Entry & RAM hooks living inside SD-resident A:\GF1HOOK.BIN.
 *
 * Linked by src/gf1_hook.ld at RAM 0x7BD96220 (loaded on demand by Flash SD-Loader).
 * Zero bytes of this file ever touch flash memory.
 */
    .section .entry, "ax", @progbits
    .align 2

    .globl hook_entry
hook_entry:
    /* int hook_entry(uint32_t event [D0], uint32_t arg [D1]) */
    jmp     hook_qmenu_on_event

/* ============================================================================
 * colour_hook_trampoline (RAM-resident inside GF1HOOK.BIN)
 *
 * Target of the 5-byte RAM-only jmp32 installed at RAM 0x7BC86289 by colour.c.
 * Entry state at RAM 0x7BC86289:
 *   A2 = colour_rec*, A3 = ctx*, A0 = A3, A1 = A2
 * ============================================================================ */
    .section .text, "ax", @progbits
    .align 2

    .globl colour_hook_trampoline
colour_hook_trampoline:
    mov     (0x7BD92000), D0
    cmp     0x7BD92100, D0
    bcs     .Lcol_passthrough
    cmp     0x7BD92200, D0
    bcc     .Lcol_passthrough

    mov     D0, (0x08, A2)               /* tone_curve (70B) */
    add     72, D0
    mov     D0, (0x14, A2)               /* matrix1_day  (GF1 Standard Day @ 0x407FA240) */
    mov     D0, (0x1C, A2)               /* matrix2_day  */
    add     16, D0
    mov     D0, (0x18, A2)               /* matrix1_warm (GF1 Standard Warm @ 0x407FA250) */
    mov     D0, (0x20, A2)               /* matrix2_warm */
    add     16, D0
    mov     D0, (0x24, A2)               /* hue_day  (12B chroma A + 12B hue B) */
    add     24, D0
    mov     D0, (0x28, A2)               /* hue_warm (12B chroma A + 12B hue B) */
    /* Neutralize non-Standard Film Mode saturation & extra_c1/c2 tables */
    mov     2, D0
    movbu   D0, (0x04, A2)
    mov     0x740061F4, D0
    mov     D0, (0x2C, A2)
    mov     0x74006214, D0
    mov     D0, (0x30, A2)

.Lcol_passthrough:
    call    gf1_colour_postproc, [D2, D3, A2, A3], 0x18
    jmp     gf1_colour_resume            /* -> 0x7BC8628E */

/* ============================================================================
 * osd_flip_hook_trampoline (RAM-resident inside GF1HOOK.BIN)
 *
 * Target of the 6-byte RAM-only patch (jmp32 + nop) installed at RAM 0x7BCAD9A5
 * by osd.c. Runs AFTER 0x400A1BA1 finishes clearing/drawing Live View OSD into
 * back buffer fb(0,0), right before 0x7BC473C9/0x7BC47CE2 flips to LCD.
 * ============================================================================ */
    .globl osd_flip_hook_trampoline
osd_flip_hook_trampoline:
    movbu   D0, (0x7412C370)             /* execute original 6-byte instruction */
    cmp     1, D0
    bne     .Losd_postdraw_done
    add     -8, SP
    mov     MDR, D0
    mov     D0, (4, SP)
    call    osd_on_flip, [], 0
    mov     (4, SP), D0
    mov     D0, MDR
    add     8, SP
.Losd_postdraw_done:
    retf    [], 0
