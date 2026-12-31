/* SPDX-License-Identifier: MIT */
#include "gf1_preview_probe.h"
#include "gf1_v122_preview_map.h"

static bool read16(gf1_probe_read read, void *opaque, uint32_t addr, uint16_t *out) {
    uint8_t b[2];
    if (!read(opaque,addr,b,2)) return false;
    *out=(uint16_t)((uint16_t)b[0] | ((uint16_t)b[1]<<8));
    return true;
}

static bool read32(gf1_probe_read read, void *opaque, uint32_t addr, uint32_t *out) {
    uint8_t b[4];
    if (!read(opaque,addr,b,4)) return false;
    *out=(uint32_t)b[0] | ((uint32_t)b[1]<<8) | ((uint32_t)b[2]<<16) | ((uint32_t)b[3]<<24);
    return true;
}
static const uint32_t feedback_addresses[GF1_AP_FB_FIELD_COUNT] = {
    GF1_AP_FB_8E_ADDR, GF1_AP_FB_90_ADDR, GF1_AP_FB_92_ADDR,
    GF1_AP_FB_94_ADDR, GF1_AP_FB_96_ADDR, GF1_AP_FB_9A_ADDR, GF1_AP_FB_A4_ADDR
};

static bool read_once(gf1_probe_read read, void *p, gf1_probe_snapshot *s) {
    uint8_t iso;
    if (!read32(read,p,GF1_AP_UI_STATE_ADDR,&s->state) ||
        !read32(read,p,GF1_AP_APP_MODE_ADDR,&s->app_mode) ||
        !read32(read,p,GF1_AP_ISP_REQUESTED_ADDR,&s->isp_requested) ||
        !read32(read,p,GF1_AP_ISP_APPLIED_ADDR,&s->isp_applied) ||
        !read32(read,p,GF1_AP_ISP_PIPELINE_ADDR,&s->isp_pipeline) ||
        !read(p, GF1_AP_SHOOTING_MODE_CANDIDATE, &s->shooting_mode, 1) ||
        !read(p, GF1_AP_SHOOTING_SUBMODE_ADDR, &s->submode, 1) ||
        !read(p, GF1_AP_MOVIE_FLAG_CANDIDATE, &s->movie_flag, 1) ||
        !read(p, GF1_AP_ISO_CODE_CANDIDATE, &iso, 1) ||
        !read16(read,p,GF1_AP_AV_CODE_ADDR,&s->exposure.aperture_code) ||
        !read16(read,p,GF1_AP_TV_CODE_ADDR,&s->exposure.shutter_code) ||
        !read16(read,p,GF1_AP_PREVIEW_FLAGS_ADDR,&s->preview_flags) ||
        !read(p, GF1_AP_PREVIEW_TV_MODE_ADDR, &s->preview_submode, 1) ||
        !read(p, GF1_AP_PREVIEW_INDICATOR_ADDR, &s->preview_indicator, 1) ||
        !read(p, GF1_AP_PREVIEW_CMD_ACTIVE_ADDR, &s->preview_cmd_active, 1))
        return false;
    s->exposure.iso_code=iso;
    if (!read32(read,p,GF1_AP_FB_VALID_RAW_ADDR,&s->feedback_valid_raw) ||
        !read(p,GF1_AP_M_ASSIST_RAW_ADDR,&s->m_assist_raw,1)) return false;
    for (unsigned i=0;i<GF1_AP_FB_FIELD_COUNT;++i)
        if (!read16(read,p,feedback_addresses[i],&s->feedback[i])) return false;
    return read16(read,p,GF1_AP_METER_FEEDBACK_ADDR,&s->meter_feedback_raw) &&
      read(p,GF1_AP_METER_UI_ADDR,&s->meter_ui_raw,1) &&
      read16(read,p,GF1_AP_LCD_BRIGHTNESS_ADDR,&s->lcd_brightness_raw) &&
      read16(read,p,GF1_AP_LCD_CONTRAST_ADDR,&s->lcd_contrast_raw) &&
      read(p,GF1_AP_OUTPUT_ROUTE_ADDR,&s->output_route_raw,1) &&
      read32(read,p,GF1_AP_OUTPUT_CONTRAST_ADDR,&s->output_contrast_raw) &&
      read32(read,p,GF1_AP_OUTPUT_BRIGHTNESS_ADDR,&s->output_brightness_raw);
}

static bool equal(const gf1_probe_snapshot *a,const gf1_probe_snapshot *b) {
    if (a->meter_feedback_raw!=b->meter_feedback_raw || a->meter_ui_raw!=b->meter_ui_raw ||
        a->lcd_brightness_raw!=b->lcd_brightness_raw || a->lcd_contrast_raw!=b->lcd_contrast_raw ||
        a->output_route_raw!=b->output_route_raw ||
        a->output_contrast_raw!=b->output_contrast_raw ||
        a->output_brightness_raw!=b->output_brightness_raw ||
        a->feedback_valid_raw!=b->feedback_valid_raw || a->m_assist_raw!=b->m_assist_raw)
        return false;
    for (unsigned i=0;i<GF1_AP_FB_FIELD_COUNT;++i)
        if (a->feedback[i]!=b->feedback[i]) return false;
    return a->state==b->state && a->app_mode==b->app_mode &&
      a->isp_requested==b->isp_requested && a->isp_applied==b->isp_applied &&
      a->isp_pipeline==b->isp_pipeline && a->shooting_mode==b->shooting_mode &&
      a->submode==b->submode && a->movie_flag==b->movie_flag &&
      a->exposure.iso_code==b->exposure.iso_code &&
      a->exposure.aperture_code==b->exposure.aperture_code &&
      a->exposure.shutter_code==b->exposure.shutter_code &&
      a->preview_flags==b->preview_flags && a->preview_submode==b->preview_submode &&
      a->preview_indicator==b->preview_indicator &&
      a->preview_cmd_active==b->preview_cmd_active;
}

static void copy_snapshot(gf1_probe_snapshot *out,const gf1_probe_snapshot *b) {
    /* Avoid libc-style aggregate copies in the freestanding SD payload. */
    out->state=b->state; out->app_mode=b->app_mode;
    out->isp_requested=b->isp_requested; out->isp_applied=b->isp_applied;
    out->isp_pipeline=b->isp_pipeline;
    out->shooting_mode=b->shooting_mode; out->submode=b->submode;
    out->movie_flag=b->movie_flag; out->preview_submode=b->preview_submode;
    out->preview_indicator=b->preview_indicator; out->preview_cmd_active=b->preview_cmd_active;
    out->preview_flags=b->preview_flags;
    out->exposure.iso_code=b->exposure.iso_code;
    out->exposure.shutter_code=b->exposure.shutter_code;
    out->exposure.aperture_code=b->exposure.aperture_code;
    out->feedback_valid_raw=b->feedback_valid_raw;
    out->m_assist_raw=b->m_assist_raw;
    out->meter_feedback_raw=b->meter_feedback_raw; out->meter_ui_raw=b->meter_ui_raw;
    out->lcd_brightness_raw=b->lcd_brightness_raw; out->lcd_contrast_raw=b->lcd_contrast_raw;
    out->output_route_raw=b->output_route_raw;
    out->output_contrast_raw=b->output_contrast_raw; out->output_brightness_raw=b->output_brightness_raw;
    for (unsigned i=0;i<GF1_AP_FB_FIELD_COUNT;++i) out->feedback[i]=b->feedback[i];
}
gf1_probe_observation gf1_probe_observe(gf1_probe_read read, void *p, gf1_probe_snapshot *out) {
    gf1_probe_snapshot a,b;
    if (!read || !out || !read_once(read,p,&a) || !read_once(read,p,&b))
        return GF1_PROBE_READ_FAILED;
    copy_snapshot(out,&b);
    return equal(&a,&b) ? GF1_PROBE_MATCHING : GF1_PROBE_CHANGING;
}
bool gf1_probe_capture(gf1_probe_read read, void *p, gf1_probe_snapshot *out) {
    gf1_probe_snapshot a,b;
    if (!read || !out || !read_once(read,p,&a) || !read_once(read,p,&b) || !equal(&a,&b))
        return false;
    copy_snapshot(out,&b);
    return true;
}

bool gf1_probe_candidate_manual(const gf1_probe_snapshot *s) {
    return s && s->state==GF1_AP_LIVE_VIEW_STATE && s->app_mode==1u &&
        s->shooting_mode==GF1_AP_M_MODE_CANDIDATE && s->movie_flag==0;
}

bool gf1_probe_native_active(const gf1_probe_snapshot *s) {
    return s && !!(s->preview_flags & GF1_AP_PREVIEW_ACTIVE_MASK);
}
