/* SPDX-License-Identifier: MIT
 * No writes to firmware variables, no firmware calls. Target reader compiled
 * only for the intentionally opted-in diagnostic build.
 */
#include "gf1_diag_target.h"
#include "gf1_v122_preview_map.h"

bool gf1_diag_allowed_read(uint32_t a,size_t n) {
    switch(a){
    case GF1_AP_UI_STATE_ADDR:
    case GF1_AP_APP_MODE_ADDR:
    case GF1_AP_ISP_REQUESTED_ADDR:
    case GF1_AP_ISP_APPLIED_ADDR:
    case GF1_AP_ISP_PIPELINE_ADDR:
    case GF1_AP_OUTPUT_CONTRAST_ADDR:
    case GF1_AP_OUTPUT_BRIGHTNESS_ADDR:
    case GF1_AP_FB_VALID_RAW_ADDR: return n==4u;
    case GF1_AP_AV_CODE_ADDR:
    case GF1_AP_TV_CODE_ADDR:
    case GF1_AP_PREVIEW_FLAGS_ADDR:
    case GF1_AP_FB_8E_ADDR:
    case GF1_AP_FB_90_ADDR:
    case GF1_AP_FB_92_ADDR:
    case GF1_AP_FB_94_ADDR:
    case GF1_AP_FB_96_ADDR:
    case GF1_AP_FB_9A_ADDR:
    case GF1_AP_METER_FEEDBACK_ADDR:
    case GF1_AP_LCD_BRIGHTNESS_ADDR:
    case GF1_AP_LCD_CONTRAST_ADDR:
    case GF1_AP_FB_A4_ADDR: return n==2u;
    case GF1_AP_SHOOTING_MODE_CANDIDATE:
    case GF1_AP_SHOOTING_SUBMODE_ADDR:
    case GF1_AP_MOVIE_FLAG_CANDIDATE:
    case GF1_AP_ISO_CODE_CANDIDATE:
    case GF1_AP_PREVIEW_TV_MODE_ADDR:
    case GF1_AP_PREVIEW_INDICATOR_ADDR:
    case GF1_AP_PREVIEW_CMD_ACTIVE_ADDR:
    case GF1_AP_METER_UI_ADDR:
    case GF1_AP_OUTPUT_ROUTE_ADDR:
    case GF1_AP_M_ASSIST_RAW_ADDR: return n==1u;
    default:return false;
    }
}

bool gf1_diag_target_read(void *unused,uint32_t addr,uint8_t *out,size_t n) {
    (void)unused;
    if(!out || !gf1_diag_allowed_read(addr,n)) return false;
#ifdef GF1_DIAG_TARGET
    uint32_t v;
    if(n==4u) v=*(const volatile uint32_t *)(uintptr_t)addr;
    else if(n==2u) v=*(const volatile uint16_t *)(uintptr_t)addr;
    else v=*(const volatile uint8_t *)(uintptr_t)addr;
    for(size_t i=0;i<n;i++) out[i]=(uint8_t)(v>>(i*8u));
    return true;
#else
    /* Host builds never dereference firmware memory. */
    return false;
#endif
}
