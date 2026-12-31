/*
 * colour.c - RAM-only 5-byte colour hook & GF1LOOKS.BIN loader/validator for DMC-GF1 v1.22.
 *
 * Safety rules:
 *   1. NEVER writes to flash. Only patches 5 bytes in RAM overlay @ 0x7BC86289.
 *   2. Verifies exact original bytes (cd cd 0f f0 18) before patching; refuses otherwise.
 *   3. Brackets the RAM code write with GF1_cache_sync_hw(0/1) @ 0x4010E403 to flush I-cache.
 *   4. Validates magic, version, size, CRC-32, FNV-1a, and every look's tone/matrix bounds.
 */
#include "colour.h"
#include "../platform/gf1_abi.h"

extern void colour_hook_trampoline(void);

static const uint8_t ORIG_BYTES[5] = { 0xCD, 0xCD, 0x0F, 0xF0, 0x18 }; /* call 0x7BC87256 */

static void encode_jmp32(uint8_t out[5], uint32_t pc, uint32_t target) {
    uint32_t rel = target - pc;
    out[0] = 0xDCu;
    out[1] = (uint8_t)(rel & 0xFFu);
    out[2] = (uint8_t)((rel >> 8) & 0xFFu);
    out[3] = (uint8_t)((rel >> 16) & 0xFFu);
    out[4] = (uint8_t)((rel >> 24) & 0xFFu);
}

static int mem_eq(const volatile uint8_t *a, const uint8_t *b, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

static void mem_cp(uint8_t *dst, const uint8_t *src, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) dst[i] = src[i];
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

int colour_install_ram_hook(void) {
    volatile uint8_t *site = (volatile uint8_t *)GF1_COLOUR_RAM_PATCH;
    uint8_t patch_bytes[5];
    encode_jmp32(patch_bytes, GF1_COLOUR_RAM_PATCH, (uint32_t)&colour_hook_trampoline);

    if (mem_eq(site, patch_bytes, 5)) {
        HOOK_STATE->ram_patch_ok = 1;
        return 1;
    }
    if (!mem_eq(site, ORIG_BYTES, 5)) {
        HOOK_STATE->ram_patch_ok = 0;
        return 0;
    }
    HOOK_STATE->active_look_ptr = 0;
    fw_cache_sync_hw(0);
    for (uint32_t i = 0; i < 5; i++) site[i] = patch_bytes[i];
    fw_cache_sync_hw(1);
    HOOK_STATE->ram_patch_ok = mem_eq(site, patch_bytes, 5) ? 1 : 0;
    return HOOK_STATE->ram_patch_ok;
}

static int validate_look_rec(const gf1_look_rec_t *r) {
    uint32_t dom = 0, sum = 0;
    for (int i = 0; i < 14; i++) {
        uint8_t lo = r->tone_exp[i] & 0x0Fu;
        uint8_t hi = (r->tone_exp[i] >> 4) & 0x0Fu;
        if (lo < 6 || lo > 13 || hi < 6 || hi > 13) return 0;
        dom += (1u << lo) + (1u << hi);
    }
    if (dom != 16384u) return 0;
    for (int i = 0; i < 28; i++) {
        if (r->tone_deltas[i] > 512u) return 0;
        sum += r->tone_deltas[i];
    }
    if (sum > 512u) return 0;
    for (int i = 0; i < 8; i++) {
        if (r->matrix_warm[i] < -512 || r->matrix_warm[i] > 512) return 0;
        if (r->matrix_day[i]  < -512 || r->matrix_day[i]  > 512) return 0;
    }
    return 1;
}

int colour_load_looks_from_sd(void) {
    hook_state_t *st = HOOK_STATE;
    st->looks_loaded = 0;
    st->valid_count  = 0;

    uint32_t sz = 16384u;
    if (fw_file_read_sd(LOOKS_CACHE, "A:\\GF1LOOKS.BIN", &sz) != 0u) {
        st->last_error = 1;
        return 0;
    }
    if (sz < sizeof(gf1_looks_hdr_t) + GF1_LOOKS_REC_SIZE || sz > 16384u) {
        st->last_error = 2;
        return 0;
    }

    const gf1_looks_hdr_t *h = (const gf1_looks_hdr_t *)LOOKS_CACHE;
    if (h->magic != GF1_LOOKS_MAGIC || h->version != GF1_LOOKS_VERSION ||
        h->rec_size != GF1_LOOKS_REC_SIZE || h->count == 0 ||
        h->count > GF1_LOOKS_MAX_COUNT || sz != 32u + h->count * 256u) {
        st->last_error = 2;
        return 0;
    }

    const uint8_t *body = LOOKS_CACHE + 32u;
    uint32_t body_len = h->count * 256u;
    if (calc_crc32(body, body_len) != h->crc32 || calc_fnv1a(body, body_len) != h->fnv1a) {
        st->last_error = 3;
        return 0;
    }

    for (uint32_t i = 0; i < h->count; i++) {
        const gf1_look_rec_t *r = (const gf1_look_rec_t *)(body + i * 256u);
        if (validate_look_rec(r)) {
            st->valid_map[st->valid_count++] = (uint8_t)i;
        }
    }
    if (st->valid_count == 0) {
        st->last_error = 4;
        return 0;
    }
    st->last_error   = 0;
    st->looks_loaded = 1;
    return 1;
}

const gf1_look_rec_t *colour_get_slot(int slot) {
    hook_state_t *st = HOOK_STATE;
    if (!st->looks_loaded || slot < 0 || slot >= st->valid_count) return 0;
    return (const gf1_look_rec_t *)(LOOKS_CACHE + 32u + (uint32_t)st->valid_map[slot] * 256u);
}

void colour_apply_slot(int slot) {
    hook_state_t *st = HOOK_STATE;
    if (slot < 0) {
        st->active_look_ptr = 0;
        return;
    }
    const gf1_look_rec_t *r = colour_get_slot(slot);
    if (!r || !colour_install_ram_hook()) {
        st->active_look_ptr = 0;
        return;
    }
    mem_cp(ACTIVE_LOOK, (const uint8_t *)&r->tone_exp[0], GF1_LOOK_BLOB_SIZE);
    st->active_look_ptr = GF1_HOOK_RAM_LOOK;
}
