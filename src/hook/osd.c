/*
 * osd.c - Zero-tear double-buffered 360x240 8-bit CLUT Film Hook OSD for DMC-GF1.
 *
 * Installs a 6-byte RAM-only post-draw hook at RAM 0x7BCAD9A5 (called at 0x400A1B06
 * with D0=1 AFTER 0x400A1BA1 finishes clearing & drawing Live View OSD into back buffer
 * fb(0,0), and BEFORE 0x7BC473C9/0x7BC47CE2 flips fb(0,0) atomically onto the LCD).
 */
#include "osd.h"
#include "../colour/colour.h"
#include "../platform/gf1_v122.h"
#include "../platform/gf1_abi.h"

#define HOOK_Y       140
#define HOOK_H       100
#define CAN_W         56
#define CAN_H         50
#define CAN_GAP       10
#define VISIBLE_CANS   5

extern void osd_flip_hook_trampoline(void);

static const uint8_t OSD_FLIP_ORIG[6] = { 0xFC, 0x82, 0x70, 0xC3, 0x12, 0x74 };

static int mem_eq6(const volatile uint8_t *a, const uint8_t *b) {
    for (int i = 0; i < 6; i++) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

int osd_install_flip_hook(void) {
    volatile uint8_t *site = (volatile uint8_t *)GF1_OSD_FLIP_PATCH;
    uint32_t rel = (uint32_t)&osd_flip_hook_trampoline - GF1_OSD_FLIP_PATCH;
    uint8_t patch[6];
    patch[0] = 0xDCu;
    patch[1] = (uint8_t)(rel & 0xFFu);
    patch[2] = (uint8_t)((rel >> 8) & 0xFFu);
    patch[3] = (uint8_t)((rel >> 16) & 0xFFu);
    patch[4] = (uint8_t)((rel >> 24) & 0xFFu);
    patch[5] = 0xCBu; /* nop */

    if (mem_eq6(site, patch)) return 1;
    if (!mem_eq6(site, OSD_FLIP_ORIG)) return 0;

    fw_cache_sync_hw(0);
    for (int i = 0; i < 6; i++) site[i] = patch[i];
    fw_cache_sync_hw(1);
    return mem_eq6(site, patch);
}

static uint8_t *get_uncached_fb(uint32_t buf_idx, uint32_t *stride_out) {
    uint32_t fb = fw_osd_get_fb(buf_idx, 0);
    if (fb < 0xB4000000u || fb > 0xBBFFFFFFu) {
        fb = (fb & 0x0FFFFFFFu) | 0xB4000000u;
    }
    *stride_out = fw_osd_get_stride();
    return (uint8_t *)fb;
}

static void fill_rect(uint8_t *fb, uint32_t stride, int x, int y, int w, int h, uint8_t col) {
    int max_w = (int)fw_osd_get_width();
    int max_h = (int)fw_osd_get_height();
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > max_w) w = max_w - x;
    if (y + h > max_h) h = max_h - y;
    for (int yy = 0; yy < h; yy++) {
        uint8_t *row = fb + (uint32_t)(y + yy) * stride + (uint32_t)x;
        for (int xx = 0; xx < w; xx++) row[xx] = col;
    }
}

static void draw_border(uint8_t *fb, uint32_t stride, int x, int y, int w, int h, uint8_t col) {
    fill_rect(fb, stride, x, y, w, 2, col);
    fill_rect(fb, stride, x, y + h - 2, w, 2, col);
    fill_rect(fb, stride, x, y, 2, h, col);
    fill_rect(fb, stride, x + w - 2, y, 2, h, col);
}

static void draw_text18(uint8_t *fb, uint32_t stride, int x, int y, const char *s, uint8_t fg) {
    const uint32_t *ptrs = (const uint32_t *)GF1_FONT18_PTRS;
    int max_w = (int)fw_osd_get_width();
    while (*s && x < max_w - 8) {
        uint8_t ch = (uint8_t)(*s++);
        if (ch < 0x20 || ch > 0x7E) ch = ' ';
        const uint8_t *g = (const uint8_t *)ptrs[ch];
        if (!g) { x += 6; continue; }
        int gw = g[1], gh = g[3];
        if (gw <= 0 || gw > 24 || gh <= 0 || gh > 24) { x += 6; continue; }
        int gstride = (gw + 7) >> 3;
        const uint8_t *bits = g + 5;
        for (int yy = 0; yy < gh; yy++) {
            uint8_t *row = fb + (uint32_t)(y + yy) * stride + (uint32_t)x;
            for (int xx = 0; xx < gw; xx++) {
                if ((bits[yy * gstride + (xx >> 3)] >> (7 - (xx & 7))) & 1u) {
                    row[xx] = fg;
                }
            }
        }
        x += gw + 1;
    }
}

static void fmt_counter(char out[8], int idx, int total) {
    out[0] = (char)('0' + (idx / 10));
    out[1] = (char)('0' + (idx % 10));
    out[2] = '/';
    out[3] = (char)('0' + (total / 10));
    out[4] = (char)('0' + (total % 10));
    out[5] = 0;
}

static void get_canister_palette(const gf1_look_rec_t *r,
                                 uint8_t *body, uint8_t *band, uint8_t *fg) {
    if (!r) {
        *body = CLUT_CHARCOAL;
        *band = CLUT_BORDER_DIM;
        *fg   = CLUT_WHITE;
        return;
    }
    int is_bw = (r->matrix_warm[4] == 0 && r->matrix_day[4] == 0);
    char b0 = r->brand[0];
    char b1 = r->brand[1];
    char n0 = r->name[0];
    char n1 = r->name[1];

    if (is_bw) {
        if (b0 == 'I') {
            *body = CLUT_SILVER;
            *band = CLUT_BLACK;
            *fg   = CLUT_BLACK;
        } else if (b0 == 'K') {
            *body = CLUT_CHARCOAL;
            *band = CLUT_KODAK_GOLD;
            *fg   = CLUT_WHITE;
        } else if (b0 == 'F' && b1 == 'u') {
            *body = CLUT_CHARCOAL;
            *band = CLUT_FUJI_GREEN;
            *fg   = CLUT_WHITE;
        } else if (b0 == 'A') {
            *body = CLUT_CHARCOAL;
            *band = CLUT_AGFA_RED;
            *fg   = CLUT_WHITE;
        } else {
            *body = CLUT_CHARCOAL;
            *band = CLUT_WHITE;
            *fg   = CLUT_WHITE;
        }
        return;
    }

    if (b0 == 'K') {
        if (n0 == 'P') {
            *body = CLUT_PORTRA_WARM;
            *band = CLUT_EKTAR_ORG;
            *fg   = CLUT_BLACK;
        } else if (n0 == 'K' || (n0 == 'E' && n1 == 'k' && r->name[4] == 'r')) {
            *body = CLUT_EKTAR_ORG;
            *band = CLUT_KODAK_GOLD;
            *fg   = CLUT_WHITE;
        } else if (n0 == 'V') {
            *body = CLUT_STEEL;
            *band = CLUT_KODAK_GOLD;
            *fg   = CLUT_WHITE;
        } else if (r->canister_pal[1] == 7u) {
            *body = CLUT_CREAM;
            *band = CLUT_CINE_CYAN;
            *fg   = CLUT_BLACK;
        } else {
            *body = CLUT_KODAK_GOLD;
            *band = CLUT_AGFA_RED;
            *fg   = CLUT_BLACK;
        }
    } else if (b0 == 'F' && b1 == 'u') {
        if (n0 == 'V') {
            *body = CLUT_FUJI_GREEN;
            *band = CLUT_LOMO_PURPLE;
            *fg   = CLUT_WHITE;
        } else if (n0 == 'E' || (n0 == 'C' && r->name[8] == 'C')) {
            *body = CLUT_TEAL;
            *band = CLUT_WHITE;
            *fg   = CLUT_WHITE;
        } else if ((n0 == 'P' && r->name[3] == 'v') || n0 == 'A' || (n0 == 'S' && n1 == 'e')) {
            *body = CLUT_FUJI_GREEN;
            *band = CLUT_CINE_CYAN;
            *fg   = CLUT_WHITE;
        } else {
            *body = CLUT_FUJI_MINT;
            *band = CLUT_WHITE;
            *fg   = CLUT_BLACK;
        }
    } else if (b0 == 'A') {
        *body = CLUT_AGFA_RED;
        *band = CLUT_KODAK_GOLD;
        *fg   = CLUT_WHITE;
    } else if (b0 == 'C') {
        if (n0 == '8') {
            *body = CLUT_CINE_BLUE;
            *band = CLUT_RED_WARN;
            *fg   = CLUT_WHITE;
        } else {
            *body = CLUT_CINE_CYAN;
            *band = CLUT_KODAK_GOLD;
            *fg   = CLUT_BLACK;
        }
    } else if (b0 == 'L') {
        *body = CLUT_LOMO_PURPLE;
        *band = CLUT_KODAK_GOLD;
        *fg   = CLUT_WHITE;
    } else {
        *body = CLUT_STEEL;
        *band = CLUT_CINE_CYAN;
        *fg   = CLUT_WHITE;
    }
}

static void draw_hook_to_fb(uint32_t buf_idx) {
    hook_state_t *st = HOOK_STATE;
    uint32_t stride = 0;
    uint8_t *fb = get_uncached_fb(buf_idx, &stride);
    int sw = (int)fw_osd_get_width();
    int total_items = (int)st->valid_count + 1;

    fill_rect(fb, stride, 0, HOOK_Y, sw, HOOK_H, CLUT_DARK_BG);
    fill_rect(fb, stride, 0, HOOK_Y, sw, 2, CLUT_KODAK_GOLD);

    if (st->selected_idx == 0u) {
        draw_text18(fb, stride, 10, HOOK_Y + 6, "NO FILM", CLUT_KODAK_GOLD);
        draw_text18(fb, stride, 108, HOOK_Y + 6, "STOCK COLOR", CLUT_WHITE);
    } else {
        const gf1_look_rec_t *cur = colour_get_slot((int)st->selected_idx - 1);
        if (cur) {
            uint8_t hb, hband, hfg;
            get_canister_palette(cur, &hb, &hband, &hfg);
            (void)hband; (void)hfg;
            uint8_t brand_col = (hb == CLUT_CHARCOAL || hb == CLUT_CINE_BLUE || hb == CLUT_STEEL)
                                ? CLUT_KODAK_GOLD : hb;
            draw_text18(fb, stride, 10, HOOK_Y + 6, cur->brand, brand_col);
            draw_text18(fb, stride, 108, HOOK_Y + 6, cur->name, CLUT_WHITE);
        }
    }
    char cnt[8];
    fmt_counter(cnt, (int)st->selected_idx, (int)st->valid_count);
    draw_text18(fb, stride, sw - 64, HOOK_Y + 6, cnt, CLUT_SILVER);

    int total_w = VISIBLE_CANS * CAN_W + (VISIBLE_CANS - 1) * CAN_GAP;
    int x0 = (sw - total_w) / 2;
    int cy = HOOK_Y + 36;

    for (int i = -2; i <= 2; i++) {
        int item = (int)st->selected_idx + i;
        while (item < 0) item += total_items;
        while (item >= total_items) item -= total_items;

        int cx = x0 + (i + 2) * (CAN_W + CAN_GAP);
        const gf1_look_rec_t *r = (item == 0) ? 0 : colour_get_slot(item - 1);
        uint8_t body_col, band_col, fg_col;
        get_canister_palette(r, &body_col, &band_col, &fg_col);

        fill_rect(fb, stride, cx + 18, cy - 6, CAN_W - 36, 4, (i == 0) ? CLUT_WHITE : CLUT_SILVER);
        fill_rect(fb, stride, cx + 2,  cy - 2, CAN_W - 4,  2, CLUT_BLACK);
        fill_rect(fb, stride, cx,      cy,     CAN_W,      CAN_H, body_col);
        fill_rect(fb, stride, cx,      cy + CAN_H - 7, CAN_W, 7, band_col);
        fill_rect(fb, stride, cx,      cy + CAN_H - 2, CAN_W, 2, CLUT_BLACK);

        if (i == 0) {
            draw_border(fb, stride, cx - 2, cy - 2, CAN_W + 4, CAN_H + 4, CLUT_WHITE);
        } else {
            draw_border(fb, stride, cx, cy, CAN_W, CAN_H, CLUT_BLACK);
        }

        if (item == 0) {
            draw_text18(fb, stride, cx + 8, cy + 5, "OFF", CLUT_WHITE);
            draw_text18(fb, stride, cx + 8, cy + 23, "STD", CLUT_SILVER);
        } else if (r) {
            char short_lbl[6];
            short_lbl[0] = 0;
            for (int k = 0; k < 5 && r->label1[k]; k++) {
                short_lbl[k] = r->label1[k];
                short_lbl[k + 1] = 0;
            }
            draw_text18(fb, stride, cx + 4, cy + 5,  short_lbl, fg_col);
            draw_text18(fb, stride, cx + 4, cy + 23, r->label2, fg_col);
        }
    }
}

void osd_on_flip(void) {
    hook_state_t *st = HOOK_STATE;
    if (!st->hook_open) return;
    draw_hook_to_fb(0u);
}

void osd_request_redraw(void) {
    fw_osd_refresh();
}

void osd_clear_hook_band(void) {
    uint32_t stride = 0;
    uint8_t *fb0 = get_uncached_fb(0u, &stride);
    int sw = (int)fw_osd_get_width();
    fill_rect(fb0, stride, 0, HOOK_Y, sw, HOOK_H, CLUT_TRANSPARENT);
    fw_osd_refresh();
}

void osd_draw_hook(void) {
    osd_request_redraw();
}

void osd_draw_error_banner(uint8_t err_code) {
    uint32_t stride = 0;
    uint8_t *fb = get_uncached_fb(0u, &stride);
    int sw = (int)fw_osd_get_width();
    const char *msg = (err_code == 1) ? "GF1LOOKS.BIN NOT FOUND" :
                      (err_code == 3) ? "GF1LOOKS.BIN BAD CHECKSUM" :
                                        "GF1LOOKS.BIN DAMAGED";
    fill_rect(fb, stride, 20, HOOK_Y + 24, sw - 40, 36, CLUT_RED_WARN);
    draw_text18(fb, stride, 36, HOOK_Y + 32, msg, CLUT_WHITE);
    fw_osd_refresh();
}
