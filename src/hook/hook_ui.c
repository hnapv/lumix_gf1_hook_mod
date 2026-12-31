/*
 * hook_ui.c - Q.MENU fast single-button hold trigger & Film Hook UI (SD-resident A:\GF1HOOK.BIN).
 *
 * Opening Film Hook:
 *   * Hold Q.MENU alone for ~0.25-0.4s (2 x 100ms RTOS timer ticks)
 *   * OR instant shortcut: Hold Q.MENU + tap RIGHT
 *   * Short tap (< 0.2s) of Q.MENU stays 100% stock Q.MENU.
 *
 * Controls while Film Hook is open:
 *   LEFT / RIGHT / Rear Dial : browse film rolls (1 tap = 1 roll, zero tear)
 *   UP / DOWN                : jump +/- 5 rolls
 *   MENU/SET / Dial Push     : load film roll & close overlay
 *   Half-shutter / Shutter   : KEEP & COMMIT current roll, close overlay, & shoot immediately
 *   DISP / Q.MENU            : cancel & restore previously committed roll
 */
#include "hook_ui.h"
#include "osd.h"
#include "../colour/colour.h"
#include "../platform/gf1_v122.h"
#include "../platform/gf1_abi.h"

static int is_qmenu_still_held(void) {
    uint32_t mask = *(volatile uint32_t *)GF1_UI_KEY_MASK;
    return (mask & HOOK_QMENU_HW_BIT) != 0u;
}

static void apply_selected_preview(uint8_t sel_idx) {
    if (sel_idx == 0u) {
        colour_apply_slot(-1);
    } else {
        colour_apply_slot((int)sel_idx - 1);
    }
}

static void hook_ui_open(void) {
    hook_state_t *st = HOOK_STATE;
    st->hold_armed = 0;
    st->hold_ticks = 0;
    fw_timer_cancel(SDLOADER_TIMER_ID);

    if (!st->looks_loaded) {
        if (!colour_load_looks_from_sd()) {
            if (st->last_error != 1) osd_draw_error_banner(st->last_error);
            return;
        }
        st->committed_idx = -1;
        st->selected_idx  = 1;
    } else {
        st->selected_idx = (st->committed_idx < 0) ? 0u : (uint8_t)(st->committed_idx + 1);
    }

    osd_install_flip_hook();
    fw_qmenu_close_restore();
    fw_set_ui_state(0x27u);
    st->hook_open = 1;

    apply_selected_preview(st->selected_idx);
    osd_draw_hook();
}

static void hook_ui_close(int commit) {
    hook_state_t *st = HOOK_STATE;
    st->hook_open  = 0;
    st->hold_armed = 0;
    st->hold_ticks = 0;
    fw_timer_cancel(SDLOADER_TIMER_ID);
    if (commit) {
        st->committed_idx = (st->selected_idx == 0u) ? (int8_t)-1 : (int8_t)(st->selected_idx - 1);
        colour_apply_slot(st->committed_idx);
    } else {
        colour_apply_slot(st->committed_idx);
    }
    osd_clear_hook_band();
    fw_qmenu_close_restore();
    fw_set_ui_state(0x01u);
}

int hook_qmenu_on_event(uint32_t event, uint32_t arg) {
    hook_state_t *st = HOOK_STATE;

    if (!st->hook_open) {
        if (event == GF1_EV_HOOK_OPEN) {
            if (fw_get_app_mode() == 1u && (*(volatile uint8_t *)GF1_QMENU_ACTIVE_FLAG) == 1u) {
                hook_ui_open();
            }
            return 1;
        }

        if (event == GF1_EV_TIMER && arg == SDLOADER_TIMER_ID) {
            if (fw_get_app_mode() != 1u ||
                (*(volatile uint8_t *)GF1_QMENU_ACTIVE_FLAG) != 1u ||
                !is_qmenu_still_held()) {
                st->hold_armed = 0;
                st->hold_ticks = 0;
                return 1;
            }
            st->hold_ticks++;
            if (st->hold_ticks >= SDLOADER_HOLD_TICKS) {
                hook_ui_open();
            } else {
                fw_timer_start_ui(SDLOADER_TIMER_ID, SDLOADER_TICK_MS);
            }
            return 1;
        }

        if (event == GF1_EV_KEY && (arg & 0xFFFFu) == GF1_KEY_RIGHT &&
            fw_get_app_mode() == 1u &&
            (*(volatile uint8_t *)GF1_QMENU_ACTIVE_FLAG) == 1u &&
            is_qmenu_still_held()) {
            hook_ui_open();
            return st->hook_open ? 1 : 0;
        }

        return 0;
    }

    if (event == GF1_EV_TIMER && arg == SDLOADER_TIMER_ID) {
        fw_timer_cancel(SDLOADER_TIMER_ID);
        return 1;
    }

    if (event == GF1_EV_KEY) {
        uint32_t k = arg & 0xFFFFu;
        uint32_t is_repeat = (arg >> 16) & 0xFFFFu;
        int total_items = (int)st->valid_count + 1;

        if (is_repeat != 0u) {
            if ((++st->repeat_div & 3u) != 0u) return 1;
        } else {
            st->repeat_div = 0u;
        }

        if (k == GF1_KEY_LEFT || k == GF1_KEY_DIAL_CCW) {
            int prev = (int)st->selected_idx - 1;
            if (prev < 0) prev = total_items - 1;
            st->selected_idx = (uint8_t)prev;
            apply_selected_preview(st->selected_idx);
            osd_draw_hook();
            return 1;
        }
        if (k == GF1_KEY_RIGHT || k == GF1_KEY_DIAL_CW) {
            int next = (int)st->selected_idx + 1;
            if (next >= total_items) next = 0;
            st->selected_idx = (uint8_t)next;
            apply_selected_preview(st->selected_idx);
            osd_draw_hook();
            return 1;
        }
        if (k == GF1_KEY_UP || k == GF1_KEY_DOWN) {
            int next = (int)st->selected_idx + ((k == GF1_KEY_UP) ? -5 : 5);
            while (next < 0) next += total_items;
            while (next >= total_items) next -= total_items;
            st->selected_idx = (uint8_t)next;
            apply_selected_preview(st->selected_idx);
            osd_draw_hook();
            return 1;
        }
        if (k == GF1_KEY_MENU_SET || k == GF1_KEY_DIAL_PUSH) {
            hook_ui_close(1);
            return 1;
        }
        if (k == GF1_KEY_DISP || k == GF1_KEY_QMENU) {
            hook_ui_close(0);
            return 1;
        }
        if (k == 0u || k == 1u || k == GF1_KEY_PLAYBACK || k == GF1_KEY_MOVIE_REC || (k >= 0x41u && k <= 0x49u)) {
            hook_ui_close(1);
            return 0;
        }
        return 1;
    }

    if (event == 0x0F000004u || event == 0x0F000008u) {
        hook_ui_close(1);
        return 0;
    }
    return 1;
}
