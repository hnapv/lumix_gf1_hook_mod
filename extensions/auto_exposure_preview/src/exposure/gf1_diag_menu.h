/* SPDX-License-Identifier: MIT
 * dev.6.2: compact diagnostic inside the already working Film Hook header.
 * Fixed-width hexadecimal text; no firmware calls or framebuffer writes. */
#ifndef GF1_DIAG_MENU_H
#define GF1_DIAG_MENU_H
#include <stdint.h>
#define GF1_MENU_DIAG_ROWS 3
#define GF1_MENU_DIAG_COLS 44
typedef struct {
    uint32_t state, app, raw, stride;
    uint16_t width, height, av, tv, meter;
    uint8_t mode, iso, meter_ui, guard;
} gf1_menu_metrics;
static inline char *gf1_menu_literal(char *p, const char *s) {
    while (*s) *p++ = *s++;
    return p;
}
static inline char *gf1_menu_hex(char *p, uint32_t v, unsigned digits) {
    const char *hex = "0123456789ABCDEF";
    while (digits) {
        --digits;
        *p++ = hex[(v >> (digits * 4u)) & 15u];
    }
    return p;
}
static inline void gf1_menu_format(const gf1_menu_metrics *v,
        char lines[GF1_MENU_DIAG_ROWS][GF1_MENU_DIAG_COLS + 1]) {
    char *p = gf1_menu_literal(lines[0], "D63 OFF S ");
    p = gf1_menu_hex(p, v->state, 8);
    p = gf1_menu_literal(p, " A ");
    p = gf1_menu_hex(p, v->app, 8);
    p = gf1_menu_literal(p, " FB ");
    *gf1_menu_hex(p, v->raw, 8) = 0;
    p = gf1_menu_literal(lines[1], "W ");
    p = gf1_menu_hex(p, v->width, 4);
    p = gf1_menu_literal(p, " H ");
    p = gf1_menu_hex(p, v->height, 4);
    p = gf1_menu_literal(p, " STR ");
    p = gf1_menu_hex(p, v->stride, 8);
    p = gf1_menu_literal(p, " GUARD ");
    *gf1_menu_hex(p, v->guard, 1) = 0;
    p = gf1_menu_literal(lines[2], "M ");
    p = gf1_menu_hex(p, v->mode, 2);
    p = gf1_menu_literal(p, " ISO ");
    p = gf1_menu_hex(p, v->iso, 2);
    p = gf1_menu_literal(p, " TV ");
    p = gf1_menu_hex(p, v->tv, 4);
    p = gf1_menu_literal(p, " AV ");
    p = gf1_menu_hex(p, v->av, 4);
    p = gf1_menu_literal(p, " EV ");
    p = gf1_menu_hex(p, v->meter, 4);
    p = gf1_menu_literal(p, " UI ");
    *gf1_menu_hex(p, v->meter_ui, 2) = 0;
}
#define GF1_LIVE_DIAG_ROWS 4
typedef struct {
    uint32_t contrast, brightness;
    uint16_t tv, av, meter, brightness_index, contrast_index, preview_flags;
    uint8_t mode, iso, meter_ui, preview_submode, preview_indicator, route;
} gf1_live_metrics;
static inline void gf1_live_format(const gf1_live_metrics *v,
       char lines[GF1_LIVE_DIAG_ROWS][GF1_MENU_DIAG_COLS + 1]) {
    char *p = gf1_menu_literal(lines[0], "D63 M ");
    p = gf1_menu_hex(p,v->mode,2);
    p = gf1_menu_literal(p," ISO ");
    p = gf1_menu_hex(p,v->iso,2);
    p = gf1_menu_literal(p," TV ");
    p = gf1_menu_hex(p,v->tv,4);
    p = gf1_menu_literal(p," AV ");
    *gf1_menu_hex(p,v->av,4)=0;
    p = gf1_menu_literal(lines[1],"EV ");
    p = gf1_menu_hex(p,v->meter,4);
    p = gf1_menu_literal(p," UI ");
    p = gf1_menu_hex(p,v->meter_ui,2);
    p = gf1_menu_literal(p," PRE ");
    p = gf1_menu_hex(p,(v->preview_flags & 0x40u)!=0u,1);
    p = gf1_menu_literal(p," SUB ");
    p = gf1_menu_hex(p,v->preview_submode,2);
    p = gf1_menu_literal(p," IND ");
    *gf1_menu_hex(p,v->preview_indicator,2)=0;
    p = gf1_menu_literal(lines[2],"OUT ");
    p = gf1_menu_hex(p,v->route,2);
    p = gf1_menu_literal(p," G ");
    p = gf1_menu_hex(p,v->contrast,8);
    p = gf1_menu_literal(p," B ");
    *gf1_menu_hex(p,v->brightness,8)=0;
    p = gf1_menu_literal(lines[3],"LCD BR ");
    p = gf1_menu_hex(p,v->brightness_index,4);
    p = gf1_menu_literal(p," CT ");
    *gf1_menu_hex(p,v->contrast_index,4)=0;
}
#endif
