/*
 * gf1_abi.S - Exact Panasonic MN103S caller-frame ABI bridge for DMC-GF1 v1.22.
 */

    .section .text.fw_file_read_sd, "ax", @progbits
    .align 2
    .globl fw_file_read_sd
fw_file_read_sd:
    add     -4, SP
    mov     D1, A0
    mov     (16, SP), A1
    call    gf1_file_read_sd, [D2, D3, A2, A3], 52
    extbu   D0
    ret     [], 4

    .section .text.fw_timer_start, "ax", @progbits
    .align 2
    .globl fw_timer_start
fw_timer_start:
    add     -4, SP
    mov     0, A0
    mov     0, A1
    call    gf1_timer_start, [D2, D3, A2, A3], 28
    ret     [], 4

    .section .text.fw_timer_start_ui, "ax", @progbits
    .align 2
    .globl fw_timer_start_ui
fw_timer_start_ui:
    add     -4, SP
    mov     gf1_ui_timer_cb, A0
    mov     0, A1
    call    gf1_timer_start, [D2, D3, A2, A3], 28
    ret     [], 4

    .section .text.fw_timer_cancel, "ax", @progbits
    .align 2
    .globl fw_timer_cancel
fw_timer_cancel:
    add     -4, SP
    call    gf1_timer_cancel, [], 4
    ret     [], 4

    .section .text.fw_timer_is_running, "ax", @progbits
    .align 2
    .globl fw_timer_is_running
fw_timer_is_running:
    add     -4, SP
    call    gf1_timer_expired, [D2], 8
    extbu   D0
    ret     [], 4

    .section .text.fw_cache_sync_hw, "ax", @progbits
    .align 2
    .globl fw_cache_sync_hw
fw_cache_sync_hw:
    add     -4, SP
    call    gf1_cache_sync_hw, [D2, D3], 8
    ret     [], 4

    .section .text.fw_qmenu_close_restore, "ax", @progbits
    .align 2
    .globl fw_qmenu_close_restore
fw_qmenu_close_restore:
    add     -4, SP
    call    gf1_qmenu_close_restore, [], 4
    ret     [], 4

    .section .text.fw_set_ui_state, "ax", @progbits
    .align 2
    .globl fw_set_ui_state
fw_set_ui_state:
    add     -4, SP
    call    gf1_set_ui_state, [], 0
    ret     [], 4

    .section .text.fw_get_app_mode, "ax", @progbits
    .align 2
    .globl fw_get_app_mode
fw_get_app_mode:
    add     -4, SP
    call    gf1_get_app_mode, [], 0
    ret     [], 4

    .section .text.fw_osd_get_width, "ax", @progbits
    .align 2
    .globl fw_osd_get_width
fw_osd_get_width:
    add     -4, SP
    call    gf1_osd_get_width, [], 0
    ret     [], 4

    .section .text.fw_osd_get_height, "ax", @progbits
    .align 2
    .globl fw_osd_get_height
fw_osd_get_height:
    add     -4, SP
    call    gf1_osd_get_height, [], 0
    ret     [], 4

    .section .text.fw_osd_refresh, "ax", @progbits
    .align 2
    .globl fw_osd_refresh
fw_osd_refresh:
    add     -4, SP
    call    gf1_osd_refresh, [], 0
    ret     [], 4

    .section .text.fw_osd_get_fb, "ax", @progbits
    .align 2
    .globl fw_osd_get_fb
fw_osd_get_fb:
    add     -4, SP
    call    gf1_osd_get_fb, [D2], 8
    ret     [], 4

    .section .text.fw_osd_get_stride, "ax", @progbits
    .align 2
    .globl fw_osd_get_stride
fw_osd_get_stride:
    add     -4, SP
    call    gf1_osd_get_stride, [], 4
    ret     [], 4
