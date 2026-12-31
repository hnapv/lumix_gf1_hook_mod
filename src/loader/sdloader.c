/*
 * sdloader.c - Minimal permanent Flash SD-Loader for Lumix DMC-GF1 v1.22.
 *
 * Flashed ONCE into code cave 0x404F0000 (hooked ONLY from Q.MENU 0x404D1FA4 & qmenu_open 0x4004BC20).
 * When the user holds Q.MENU alone for ~0.25s (2 x 100ms one-shot UI timer ticks):
 *   1. Reads A:\GF1HOOK.BIN from the SD card into static free RAM @ 0x7BD96200.
 *   2. Validates magic ("GF1H"), version, size, entry VMA, CRC-32, and FNV-1a.
 *   3. Syncs MN103S I-cache via gf1_cache_sync_hw(0/1) @ 0x4010E403.
 *   4. Transfers control to GF1HOOK.BIN in RAM -> opens Film Hook!
 *
 * Short tap (< 0.2s) or missing SD / GF1HOOK.BIN -> 100% stock Q.MENU, zero side effects.
 */
#include "sdloader.h"
#include "../platform/gf1_abi.h"

static void state_ensure_init(void) {
    hook_state_t *st = HOOK_STATE;
    if (st->magic == HOOK_STATE_MAGIC) return;
    volatile uint8_t *p = (volatile uint8_t *)st;
    for (uint32_t i = 0; i < sizeof(hook_state_t); i++) p[i] = 0;
    st->committed_idx = -1;
    st->magic = HOOK_STATE_MAGIC;
}

static uint32_t calc_crc32(const uint8_t *buf, uint32_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < len; i++) {
        crc ^= buf[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

static uint32_t calc_fnv1a(const uint8_t *buf, uint32_t len) {
    uint32_t h = 0x811C9DC5u;
    for (uint32_t i = 0; i < len; i++) {
        h = (h ^ buf[i]) * 0x01000193u;
    }
    return h;
}

static int try_load_hook_from_sd(void) {
    uint32_t sz = GF1_HOOK_RAM_MOD_MAX;
    if (fw_file_read_sd((void *)GF1_HOOK_RAM_MOD, "A:\\GF1HOOK.BIN", &sz) != 0u) {
        return 0;
    }
    if (sz <= sizeof(gf1_hook_hdr_t) || sz > GF1_HOOK_RAM_MOD_MAX) {
        return 0;
    }
    const gf1_hook_hdr_t *h = HOOK_HDR;
    if (h->magic != GF1_HOOK_MAGIC || h->version != GF1_HOOK_VERSION ||
        h->entry_vma != GF1_HOOK_RAM_MOD_CODE ||
        h->code_size == 0u ||
        sizeof(gf1_hook_hdr_t) + h->code_size != sz) {
        return 0;
    }
    const uint8_t *body = (const uint8_t *)(GF1_HOOK_RAM_MOD + sizeof(gf1_hook_hdr_t));
    if (calc_crc32(body, h->code_size) != h->crc32 ||
        calc_fnv1a(body, h->code_size) != h->fnv1a) {
        return 0;
    }
    fw_cache_sync_hw(0);
    fw_cache_sync_hw(1);
    return 1;
}

void sdloader_on_qmenu_open(void) {
    state_ensure_init();
    hook_state_t *st = HOOK_STATE;
    st->hold_ticks   = 0;
    st->hook_checked = 0;

    /* NOTE: At 0x4004BC20 (inside qmenu_open, invoked from key scan 0x40024EF0),
     * GF1 has NOT yet copied the current key frame into GF1_UI_KEY_MASK (that
     * copy happens immediately after at 0x40024F14). Always arm the 100ms poll
     * timer here; on tick #1 (100ms later) GF1_UI_KEY_MASK is live, so a short
     * Q.MENU tap immediately cancels with zero side effects while a 1.0s hold
     * opens Film Hook automatically. */
    st->hold_armed = 1;
    fw_timer_start_ui(SDLOADER_TIMER_ID, SDLOADER_TICK_MS);
}

static int load_and_open_hook(void) {
    hook_state_t *st = HOOK_STATE;
    st->hold_armed = 0;
    st->hold_ticks = 0;
    fw_timer_cancel(SDLOADER_TIMER_ID);
    if (!try_load_hook_from_sd()) {
        st->hook_checked = 1;
        return 1;
    }
    st->hook_loaded = 1;
    gf1_hook_entry_fn entry = (gf1_hook_entry_fn)HOOK_HDR->entry_vma;
    return entry(GF1_EV_HOOK_OPEN, 0u);
}

int sdloader_qmenu_hook(uint32_t event, uint32_t arg) {
    state_ensure_init();
    hook_state_t *st = HOOK_STATE;

    if (st->hook_loaded &&
        HOOK_HDR->magic == GF1_HOOK_MAGIC &&
        HOOK_HDR->entry_vma == GF1_HOOK_RAM_MOD_CODE) {
        gf1_hook_entry_fn entry = (gf1_hook_entry_fn)HOOK_HDR->entry_vma;
        return entry(event, arg);
    }

    if (event == GF1_EV_TIMER && arg == SDLOADER_TIMER_ID) {
        uint32_t ui_keys = *(volatile uint32_t *)GF1_UI_KEY_MASK;
        if ((*(volatile uint8_t *)GF1_QMENU_ACTIVE_FLAG) != 1u ||
            (ui_keys & SDLOADER_QMENU_BIT) == 0u ||
            st->hook_checked) {
            st->hold_armed = 0;
            st->hold_ticks = 0;
            return 1;
        }
        st->hold_ticks++;
        if (st->hold_ticks >= SDLOADER_HOLD_TICKS) {
            return load_and_open_hook();
        }
        fw_timer_start_ui(SDLOADER_TIMER_ID, SDLOADER_TICK_MS);
        return 1;
    }

    /* Instant shortcut: Hold Q.MENU + tap RIGHT opens immediately. */
    if (event == GF1_EV_KEY && (arg & 0xFFFFu) == GF1_KEY_RIGHT &&
        (*(volatile uint8_t *)GF1_QMENU_ACTIVE_FLAG) == 1u &&
        ((*(volatile uint32_t *)GF1_UI_KEY_MASK) & SDLOADER_QMENU_BIT) != 0u &&
        !st->hook_checked) {
        return load_and_open_hook();
    }

    return 0;
}
