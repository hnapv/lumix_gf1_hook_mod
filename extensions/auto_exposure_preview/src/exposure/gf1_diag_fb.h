/* SPDX-License-Identifier: MIT
 * Diagnostic-only framebuffer checks. The 0x1064D000 and 0x106CB900
 * returns are explicit constants in the stock plane-0 getter at 0x7BC4723F.
 * Use the same uncached alias as the reviewed upstream renderer, but never
 * accept an arbitrary low pointer or a framebuffer extending beyond RAM.
 */
#ifndef GF1_DIAG_FB_H
#define GF1_DIAG_FB_H
#include <stdbool.h>
#include <stdint.h>
static inline bool gf1_diag_fb_address(uint32_t raw, uint32_t stride,
                                     uint32_t width, uint32_t height,
                                     uint32_t *address) {
    if (!address || width!=360u || height!=240u ||
        stride<width || stride>4096u) return false;
    uint32_t a=raw;
    if ((raw>=0x74000000u && raw<=0x7BFFFFFFu) ||
        raw==0x1064D000u || raw==0x106CB900u)
        a=(raw&0x0FFFFFFFu)|0xB4000000u;
    if (a<0xB4000000u || a>0xBC000000u-height*stride) return false;
    *address=a;
    return true;
}
#endif
