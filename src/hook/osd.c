/*
 * osd.c - Zero-tear double-buffered 360x240 8-bit CLUT Film Hook OSD for DMC-GF1.
 *
 * Installs a 6-byte RAM-only post-draw hook at RAM 0x7BCAD9A5 (called at 0x400A1B06
 * with D0=1 AFTER 0x400A1BA1 finishes clearing & drawing Live View OSD into back buffer
 * fb(0,0), and BEFORE 0x7BC473C9/0x7BC47CE2 flips fb(0,0) atomically onto the LCD).
 *
 * Visual layout (360 x 240 square-pixel OSD, bottom bar y = 128..239):
 *   - Header (y = 128..154): Brand + Film Name (GF1 native FONT18, auto-spaced) + counter
 *   - 5 vertical 35mm film canisters (46 x 68 px, ratio 1:1.48) with:
 *       * top protruding spool hub + crimped metallic top/bottom caps
 *       * 3D cylindrical left highlight & right shadow + brand lower accent band
 *       * right-side 35mm film leader strip with 4 sprocket perforations
 *       * crisp centered 5x7 micro-font labels (max 6 chars = 35 px -> never overflows)
 */
#include "osd.h"
#include "../colour/colour.h"
#include "../platform/gf1_v122.h"
#include "../platform/gf1_abi.h"

#define HOOK_Y       128
#define HOOK_H       112
#define CAN_W         46
#define CAN_BODY_H    52
#define CAN_GAP       16
#define VISIBLE_CANS   5

extern void osd_flip_hook_trampoline(void);

static const uint8_t OSD_FLIP_ORIG[6] = { 0xFC, 0x82, 0x70, 0xC3, 0x12, 0x74 };

/* Compact 5x7 column-major bitmap font (bit 0 = top row, bit 6 = bottom row). */
static const uint8_t FONT5X7_DIGITS[10][5] = {
    { 0x3E, 0x51, 0x49, 0x45, 0x3E }, /* 0 */
    { 0x00, 0x42, 0x7F, 0x40, 0x00 }, /* 1 */
    { 0x62, 0x51, 0x49, 0x49, 0x46 }, /* 2 */
    { 0x22, 0x41, 0x49, 0x49, 0x36 }, /* 3 */
    { 0x18, 0x14, 0x12, 0x7F, 0x10 }, /* 4 */
    { 0x27, 0x45, 0x45, 0x45, 0x39 }, /* 5 */
    { 0x3C, 0x4A, 0x49, 0x49, 0x30 }, /* 6 */
    { 0x01, 0x71, 0x09, 0x05, 0x03 }, /* 7 */
    { 0x36, 0x49, 0x49, 0x49, 0x36 }, /* 8 */
    { 0x06, 0x49, 0x49, 0x29, 0x1E }, /* 9 */
};

static const uint8_t FONT5X7_ALPHA[26][5] = {
    { 0x7E, 0x11, 0x11, 0x11, 0x7E }, /* A */
    { 0x7F, 0x49, 0x49, 0x49, 0x36 }, /* B */
    { 0x3E, 0x41, 0x41, 0x41, 0x22 }, /* C */
    { 0x7F, 0x41, 0x41, 0x22, 0x1C }, /* D */
    { 0x7F, 0x49, 0x49, 0x49, 0x41 }, /* E */
    { 0x7F, 0x09, 0x09, 0x09, 0x01 }, /* F */
    { 0x3E, 0x41, 0x49, 0x49, 0x7A }, /* G */
    { 0x7F, 0x08, 0x08, 0x08, 0x7F }, /* H */
    { 0x00, 0x41, 0x7F, 0x41, 0x00 }, /* I */
    { 0x20, 0x40, 0x41, 0x3F, 0x01 }, /* J */
    { 0x7F, 0x08, 0x14, 0x22, 0x41 }, /* K */
    { 0x7F, 0x40, 0x40, 0x40, 0x40 }, /* L */
    { 0x7F, 0x02, 0x0C, 0x02, 0x7F }, /* M */
    { 0x7F, 0x04, 0x08, 0x10, 0x7F }, /* N */
    { 0x3E, 0x41, 0x41, 0x41, 0x3E }, /* O */
    { 0x7F, 0x09, 0x09, 0x09, 0x06 }, /* P */
    { 0x3E, 0x41, 0x51, 0x21, 0x5E }, /* Q */
    { 0x7F, 0x09, 0x19, 0x29, 0x46 }, /* R */
    { 0x26, 0x49, 0x49, 0x49, 0x32 }, /* S */
    { 0x01, 0x01, 0x7F, 0x01, 0x01 }, /* T */
    { 0x3F, 0x40, 0x40, 0x40, 0x3F }, /* U */
    { 0x1F, 0x20, 0x40, 0x20, 0x1F }, /* V */
    { 0x3F, 0x40, 0x38, 0x40, 0x3F }, /* W */
    { 0x63, 0x14, 0x08, 0x14, 0x63 }, /* X */
    { 0x07, 0x08, 0x70, 0x08, 0x07 }, /* Y */
    { 0x61, 0x51, 0x49, 0x45, 0x43 }, /* Z */
};

static const uint8_t FONT5X7_SYM[6][5] = {
    { 0x00, 0x00, 0x00, 0x00, 0x00 }, /* space */
    { 0x08, 0x08, 0x08, 0x08, 0x08 }, /* - */
    { 0x08, 0x08, 0x3E, 0x08, 0x08 }, /* + */
    { 0x20, 0x10, 0x08, 0x04, 0x02 }, /* / */
    { 0x00, 0x60, 0x60, 0x00, 0x00 }, /* . */
    { 0x36, 0x49, 0x55, 0x22, 0x50 }, /* & */
};

static const uint8_t *glyph5x7(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - ('a' - 'A'));
    if (c >= '0' && c <= '9') return FONT5X7_DIGITS[c - '0'];
    if (c >= 'A' && c <= 'Z') return FONT5X7_ALPHA[c - 'A'];
    if (c == '-') return FONT5X7_SYM[1];
    if (c == '+') return FONT5X7_SYM[2];
    if (c == '/') return FONT5X7_SYM[3];
    if (c == '.') return FONT5X7_SYM[4];
    if (c == '&') return FONT5X7_SYM[5];
    return FONT5X7_SYM[0];
}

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

static int draw_text18_clipped(uint8_t *fb, uint32_t stride, int x, int y,
                               int max_x, const char *s, uint8_t fg) {
    const uint32_t *ptrs = (const uint32_t *)GF1_FONT18_PTRS;
    while (*s) {
        uint8_t ch = (uint8_t)(*s++);
        if (ch < 0x20 || ch > 0x7E) ch = ' ';
        const uint8_t *g = (const uint8_t *)ptrs[ch];
        if (!g) {
            if (x + 5 > max_x) break;
            x += 5;
            continue;
        }
        int gw = g[1], gh = g[3];
        if (gw <= 0 || gw > 24 || gh <= 0 || gh > 24) {
            if (x + 5 > max_x) break;
            x += 5;
            continue;
        }
        if (x + gw > max_x) break;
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
    return x;
}

static void draw_text5x7_centered(uint8_t *fb, uint32_t stride,
                                  int box_x, int box_w, int y,
                                  const char *s, int max_chars, uint8_t fg) {
    int len = 0;
    while (s[len] && len < max_chars) len++;
    while (len > 0 && s[len - 1] == ' ') len--;
    if (len == 0) return;

    int text_w = len * 6 - 1;
    int x = box_x + (box_w - text_w) / 2;
    for (int i = 0; i < len; i++) {
        const uint8_t *cols = glyph5x7(s[i]);
        for (int cx = 0; cx < 5; cx++) {
            uint8_t bits = cols[cx];
            for (int cy = 0; cy < 7; cy++) {
                if ((bits >> cy) & 1u) {
                    fb[(uint32_t)(y + cy) * stride + (uint32_t)(x + cx)] = fg;
                }
            }
        }
        x += 6;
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

static void draw_film_canister(uint8_t *fb, uint32_t stride,
                               int cx, int cy, int selected,
                               const gf1_look_rec_t *r) {
    uint8_t body_col, band_col, fg_col;
    get_canister_palette(r, &body_col, &band_col, &fg_col);

    /* 1. Protruding top 35mm spool hub (16 x 6 px, centered) */
    uint8_t spool_col = selected ? CLUT_WHITE : CLUT_SILVER;
    fill_rect(fb, stride, cx + 14, cy,     18, 6, CLUT_BLACK);
    fill_rect(fb, stride, cx + 15, cy + 1, 16, 5, spool_col);
    fill_rect(fb, stride, cx + 22, cy + 1,  2, 4, CLUT_BORDER_DIM);

    /* 2. Top crimped steel end-cap (48 x 5 px, 1 px overhang) */
    fill_rect(fb, stride, cx - 1, cy + 6, 48, 5, CLUT_BLACK);
    fill_rect(fb, stride, cx,     cy + 7, 46, 2, CLUT_BORDER_DIM);
    fill_rect(fb, stride, cx + 3, cy + 7,  6, 2, CLUT_SILVER);

    /* 3. Right-side 35mm film leader strip with 4 sprocket holes */
    int fx = cx + CAN_W;
    int fy = cy + 18;
    fill_rect(fb, stride, fx,     fy,     6, 36, CLUT_BLACK);
    fill_rect(fb, stride, fx + 1, fy + 2, 4, 32, CLUT_CHARCOAL);
    for (int s = 0; s < 4; s++) {
        fill_rect(fb, stride, fx + 2, fy + 4 + s * 8, 2, 3, CLUT_SILVER);
    }

    /* 4. Cylindrical main canister body (46 x 52 px) */
    int by = cy + 11;
    fill_rect(fb, stride, cx, by,      CAN_W, 40, body_col);
    fill_rect(fb, stride, cx, by + 40, CAN_W,  1, CLUT_BLACK);
    fill_rect(fb, stride, cx, by + 41, CAN_W, 11, band_col);
    /* Cylindrical 3D shading: left highlight + right shadow */
    fill_rect(fb, stride, cx,             by, 1, CAN_BODY_H, CLUT_BLACK);
    fill_rect(fb, stride, cx + 2,         by, 1, CAN_BODY_H, CLUT_WHITE);
    fill_rect(fb, stride, cx + CAN_W - 2, by, 2, CAN_BODY_H, CLUT_BLACK);

    /* 5. Bottom crimped steel end-cap (48 x 5 px, 1 px overhang) */
    int bot_y = by + CAN_BODY_H;
    fill_rect(fb, stride, cx - 1, bot_y,     48, 5, CLUT_BLACK);
    fill_rect(fb, stride, cx,     bot_y + 1, 46, 2, CLUT_BORDER_DIM);
    fill_rect(fb, stride, cx + 3, bot_y + 1,  6, 2, CLUT_SILVER);

    /* 6. Selection frame (encloses canister + film leader cleanly) + Kodak Gold pointer */
    if (selected) {
        draw_border(fb, stride, cx - 3, cy + 4, CAN_W + 11, CAN_BODY_H + 14, CLUT_WHITE);
        int mid = cx + CAN_W / 2;
        fill_rect(fb, stride, mid,     bot_y + 7, 1, 1, CLUT_KODAK_GOLD);
        fill_rect(fb, stride, mid - 2, bot_y + 8, 5, 1, CLUT_KODAK_GOLD);
        fill_rect(fb, stride, mid - 4, bot_y + 9, 9, 1, CLUT_KODAK_GOLD);
    }

    /* 7. Centered 5x7 micro-font labels inside the canister (max 6 chars = 35 px <= 40 px inner) */
    if (!r) {
        draw_text5x7_centered(fb, stride, cx + 3, CAN_W - 5, by + 10, "OFF", 6, fg_col);
        draw_text5x7_centered(fb, stride, cx + 3, CAN_W - 5, by + 23, "STOCK", 6, CLUT_SILVER);
    } else {
        const char *l1 = r->label1;
        const char *l2 = r->label2;
        /* If line 2 is empty and line 1 has a space (e.g. "CLASSIC NEG"), wrap word 2 onto line 2 */
        char line1_buf[7];
        int i = 0;
        if (l2[0] == 0) {
            int sp = -1;
            for (int k = 0; l1[k] && k < 15; k++) {
                if (l1[k] == ' ') { sp = k; break; }
            }
            if (sp > 0 && l1[sp + 1] != 0) {
                int n1 = (sp > 6) ? 6 : sp;
                for (i = 0; i < n1; i++) line1_buf[i] = l1[i];
                line1_buf[n1] = 0;
                l1 = line1_buf;
                l2 = r->label1 + sp + 1;
            }
        }
        draw_text5x7_centered(fb, stride, cx + 3, CAN_W - 5, by + 10, l1, 6, fg_col);
        if (l2[0] != 0) {
            draw_text5x7_centered(fb, stride, cx + 3, CAN_W - 5, by + 23, l2, 6, fg_col);
        }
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
    fill_rect(fb, stride, 0, HOOK_Y + 25, sw, 1, CLUT_BORDER_DIM);

    int title_max_x = sw - 82;
    if (st->selected_idx == 0u) {
        int nx = draw_text18_clipped(fb, stride, 8, HOOK_Y + 4, title_max_x, "NO FILM", CLUT_KODAK_GOLD);
        draw_text18_clipped(fb, stride, nx + 8, HOOK_Y + 4, title_max_x, "STOCK COLOR", CLUT_WHITE);
    } else {
        const gf1_look_rec_t *cur = colour_get_slot((int)st->selected_idx - 1);
        if (cur) {
            uint8_t hb, hband, hfg;
            get_canister_palette(cur, &hb, &hband, &hfg);
            (void)hband; (void)hfg;
            uint8_t brand_col = (hb == CLUT_CHARCOAL || hb == CLUT_CINE_BLUE || hb == CLUT_STEEL)
                                ? CLUT_KODAK_GOLD : hb;
            int nx = draw_text18_clipped(fb, stride, 8, HOOK_Y + 4, title_max_x, cur->brand, brand_col);
            draw_text18_clipped(fb, stride, nx + 8, HOOK_Y + 4, title_max_x, cur->name, CLUT_WHITE);
        }
    }
    char cnt[8];
    fmt_counter(cnt, (int)st->selected_idx, (int)st->valid_count);
    draw_text18_clipped(fb, stride, sw - 76, HOOK_Y + 4, sw - 4, cnt, CLUT_SILVER);

    int total_w = VISIBLE_CANS * CAN_W + (VISIBLE_CANS - 1) * CAN_GAP;
    int x0 = (sw - total_w) / 2 - 2;
    int cy = HOOK_Y + 32;

    for (int i = -2; i <= 2; i++) {
        int item = (int)st->selected_idx + i;
        while (item < 0) item += total_items;
        while (item >= total_items) item -= total_items;

        int cx = x0 + (i + 2) * (CAN_W + CAN_GAP);
        const gf1_look_rec_t *r = (item == 0) ? 0 : colour_get_slot(item - 1);
        draw_film_canister(fb, stride, cx, cy, (i == 0), r);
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
    fill_rect(fb, stride, 20, HOOK_Y + 36, sw - 40, 36, CLUT_RED_WARN);
    draw_text18_clipped(fb, stride, 30, HOOK_Y + 44, sw - 26, msg, CLUT_WHITE);
    fw_osd_refresh();
}
