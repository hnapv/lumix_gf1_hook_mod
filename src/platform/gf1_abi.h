/*
 * gf1_abi.h - Verified GCC (-mno-am33) -> Panasonic MN103S firmware ABI bridge.
 */
#ifndef GF1_ABI_H
#define GF1_ABI_H

#include <stdint.h>

uint32_t fw_file_read_sd(void *dst, const char *path, uint32_t *len_inout);
uint32_t fw_timer_start(uint32_t id, uint32_t ms);
uint32_t fw_timer_start_ui(uint32_t id, uint32_t ms);
void     fw_timer_cancel(uint32_t id);
uint32_t fw_timer_is_running(uint32_t id);
uint32_t fw_cache_sync_hw(int enable);
void     fw_qmenu_close_restore(void);
void     fw_set_ui_state(uint32_t st);
uint32_t fw_get_app_mode(void);
uint16_t fw_osd_get_width(void);
uint16_t fw_osd_get_height(void);
void     fw_osd_refresh(void);
uint32_t fw_osd_get_fb(uint32_t buf_idx, uint32_t plane);
uint32_t fw_osd_get_stride(void);

#endif /* GF1_ABI_H */
