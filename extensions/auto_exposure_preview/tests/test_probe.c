#include "gf1_preview_probe.h"
#include "gf1_v122_preview_map.h"
#include <assert.h>
#include <stdio.h>
typedef struct {
    uint8_t mode, movie, iso, submode, preview;
    uint32_t state, app, isp_req, isp_applied, isp_pipeline;
    uint16_t av,tv,flags;
    uint16_t fb[GF1_AP_FB_FIELD_COUNT];
    uint32_t contrast,brightness;
    uint16_t meter;
    bool display_torn;
    unsigned count;
    bool torn, fb_torn, fail;
} memory;
static bool read_mem(void *p,uint32_t addr,uint8_t *out,size_t n){
    memory *m=p;
    uint32_t value;
    ++m->count;
    if(m->fail) return false;
    switch(addr){
    case GF1_AP_UI_STATE_ADDR: value=m->state; break;
    case GF1_AP_APP_MODE_ADDR: value=m->app; break;
    case GF1_AP_ISP_REQUESTED_ADDR: value=m->isp_req; break;
    case GF1_AP_ISP_APPLIED_ADDR: value=m->isp_applied; break;
    case GF1_AP_ISP_PIPELINE_ADDR: value=m->isp_pipeline; break;
    case GF1_AP_SHOOTING_MODE_CANDIDATE: value=m->mode;break;
    case GF1_AP_SHOOTING_SUBMODE_ADDR: value=0;break;
    case GF1_AP_MOVIE_FLAG_CANDIDATE: value=m->movie;break;
    case GF1_AP_ISO_CODE_CANDIDATE: value=m->iso+(m->torn && m->count>30);break;
    case GF1_AP_AV_CODE_ADDR: value=m->av;break;
    case GF1_AP_TV_CODE_ADDR: value=m->tv;break;
    case GF1_AP_PREVIEW_FLAGS_ADDR: value=m->flags;break;
    case GF1_AP_PREVIEW_TV_MODE_ADDR: value=m->submode;break;
    case GF1_AP_PREVIEW_INDICATOR_ADDR: value=m->preview;break;
    case GF1_AP_PREVIEW_CMD_ACTIVE_ADDR: value=(m->preview!=0);break;
    case GF1_AP_FB_VALID_RAW_ADDR: value=1;break;
    case GF1_AP_M_ASSIST_RAW_ADDR: value=1;break;
    case GF1_AP_FB_8E_ADDR: value=m->fb[0];break;
    case GF1_AP_FB_90_ADDR: value=m->fb[1];break;
    case GF1_AP_FB_92_ADDR: value=m->fb[2];break;
    case GF1_AP_FB_94_ADDR: value=m->fb[3]+(m->fb_torn && m->count>30);break;
    case GF1_AP_FB_96_ADDR: value=m->fb[4];break;
    case GF1_AP_FB_9A_ADDR: value=m->fb[5];break;
    case GF1_AP_FB_A4_ADDR: value=m->fb[6];break;
    case GF1_AP_METER_FEEDBACK_ADDR: value=m->meter;break;
    case GF1_AP_METER_UI_ADDR: value=m->meter&255;break;
    case GF1_AP_LCD_BRIGHTNESS_ADDR: value=3;break;
    case GF1_AP_LCD_CONTRAST_ADDR: value=3;break;
    case GF1_AP_OUTPUT_ROUTE_ADDR: value=1;break;
    case GF1_AP_OUTPUT_CONTRAST_ADDR: value=m->contrast+(m->display_torn && m->count>31);break;
    case GF1_AP_OUTPUT_BRIGHTNESS_ADDR: value=m->brightness;break;
    default:return false;
    }
    if(n!=1 && n!=2 && n!=4) return false;
    for(size_t i=0;i<n;i++) out[i]=(uint8_t)(value>>(8*i));
    return true;
}
int main(void){
    memory m={.mode=0x12,.state=1,.app=1,.iso=5,.av=0x1234,.tv=0xFEDC};
    gf1_probe_snapshot s={0};
    assert(gf1_probe_capture(read_mem,&m,&s));
    assert(gf1_probe_candidate_manual(&s));
    assert(s.exposure.aperture_code==0x1234 && s.exposure.shutter_code==0xFEDC);
    assert(s.exposure.iso_code==5 && !gf1_probe_native_active(&s));
    m.flags=0x40;m.submode=1;m.preview=2;
    assert(gf1_probe_capture(read_mem,&m,&s));
    assert(gf1_probe_native_active(&s) && s.preview_cmd_active==1 && s.preview_submode==1);
    m.isp_req=2;m.isp_applied=1;m.isp_pipeline=0x12345678;
    assert(gf1_probe_capture(read_mem,&m,&s) && s.isp_requested==2 && s.isp_applied==1 && s.isp_pipeline==0x12345678);
    m.fb[3]=0x1234;m.fb[6]=0xabcd;
    assert(gf1_probe_capture(read_mem,&m,&s));
    assert(s.feedback_valid_raw==1 && s.m_assist_raw==1 && s.feedback[3]==0x1234 && s.feedback[6]==0xabcd);
    m.fb_torn=true;m.count=0;
    assert(!gf1_probe_capture(read_mem,&m,&s) && s.feedback[3]==0x1234);
    m.fb_torn=false;
    m.meter=0xfffd;m.contrast=80;m.brightness=0x1ff;
    assert(gf1_probe_capture(read_mem,&m,&s));
    assert(s.meter_feedback_raw==0xfffd && s.meter_ui_raw==0xfd &&
           s.output_contrast_raw==80 && s.output_brightness_raw==0x1ff);
    m.display_torn=true;m.count=0;
    assert(!gf1_probe_capture(read_mem,&m,&s) && s.output_contrast_raw==80);
    m.display_torn=false;
    m.state=0x101;
    assert(gf1_probe_capture(read_mem,&m,&s) && !gf1_probe_candidate_manual(&s));
    m.state=1;m.app=2;
    assert(gf1_probe_capture(read_mem,&m,&s) && !gf1_probe_candidate_manual(&s));
    m.app=1;m.mode=0x10;
    assert(gf1_probe_capture(read_mem,&m,&s) && !gf1_probe_candidate_manual(&s));
    m.mode=0x11;
    assert(gf1_probe_capture(read_mem,&m,&s) && !gf1_probe_candidate_manual(&s));
    m.mode=0x12;m.movie=1;
    assert(gf1_probe_capture(read_mem,&m,&s) && !gf1_probe_candidate_manual(&s));
    m.movie=0;m.state=0x27;
    assert(gf1_probe_capture(read_mem,&m,&s) && !gf1_probe_candidate_manual(&s));
    m.fail=true;
    assert(!gf1_probe_capture(read_mem,&m,&s) && s.state==0x27);
    m.fail=false;m.torn=true;m.count=0;
    assert(!gf1_probe_capture(read_mem,&m,&s) && s.exposure.iso_code==5);
    assert(!gf1_probe_capture(NULL,&m,&s));
    assert(!gf1_probe_capture(read_mem,&m,NULL));
    m.count=0;
    assert(gf1_probe_observe(read_mem,&m,&s)==GF1_PROBE_CHANGING && s.exposure.iso_code==6);
    m.torn=false;m.count=0;
    assert(gf1_probe_observe(read_mem,&m,&s)==GF1_PROBE_MATCHING && s.exposure.iso_code==5);
    m.fail=true;m.count=0;
    assert(gf1_probe_observe(read_mem,&m,&s)==GF1_PROBE_READ_FAILED && s.exposure.iso_code==5);
    puts("GF1 read-only probe: all host assertions passed");
    return 0;
}
