/* SPDX-License-Identifier: MIT */
#include "gf1_diag_text.h"
static char *literal(char *out,const char *s) {
    while(*s) *out++=*s++;
    return out;
}
static char *hex(char *out,uint32_t v,unsigned digits) {
    static const char chars[]="0123456789ABCDEF";
    while(digits) {
        --digits;
        *out++=chars[(v>>(digits*4))&15u];
    }
    return out;
}
bool gf1_diag_format_raw(const gf1_probe_snapshot *s,char lines[GF1_DIAG_LINES][GF1_DIAG_COLS+1]){
    char *p;
    if(!s || !lines) return false;
    p=literal(lines[0],"DIAG MODE ");
    p=hex(p,s->shooting_mode,2);p=literal(p," SUB ");
    p=hex(p,s->submode,2);p=literal(p," MOV ");
    *hex(p,s->movie_flag,2)=0;
    p=literal(lines[1],"ISO ");p=hex(p,s->exposure.iso_code,4);
    p=literal(p," TV ");p=hex(p,s->exposure.shutter_code,4);
    p=literal(p," AV ");*hex(p,s->exposure.aperture_code,4)=0;
    p=literal(lines[2],"PREVIEW ");p=hex(p,(uint32_t)gf1_probe_native_active(s),1);
    p=literal(p," SUB ");p=hex(p,s->preview_submode,2);
    p=literal(p," UI ");p=hex(p,s->preview_indicator,2);
    p=literal(p," CMD ");*hex(p,s->preview_cmd_active,2)=0;
    p=literal(lines[3],"REQ ");p=hex(p,s->isp_requested,8);
    p=literal(p," AP ");p=hex(p,s->isp_applied,8);
    p=literal(p," PIPE ");*hex(p,s->isp_pipeline,8)=0;
    p=literal(lines[4],"FB ");p=hex(p,s->feedback_valid_raw,8);
    p=literal(p," AM ");p=hex(p,s->m_assist_raw,2);
    p=literal(p," 8E ");p=hex(p,s->feedback[0],4);
    p=literal(p," 90 ");*hex(p,s->feedback[1],4)=0;
    p=literal(lines[5],"92 ");p=hex(p,s->feedback[2],4);
    p=literal(p," 94 ");p=hex(p,s->feedback[3],4);
    p=literal(p," 96 ");p=hex(p,s->feedback[4],4);
    p=literal(p," 9A ");p=hex(p,s->feedback[5],4);
    p=literal(p," A4 ");*hex(p,s->feedback[6],4)=0;
    p=literal(lines[6],"METER ");p=hex(p,s->meter_feedback_raw,4);
    p=literal(p," UI ");p=hex(p,s->meter_ui_raw,2);
    p=literal(p," BR ");p=hex(p,s->lcd_brightness_raw,4);
    p=literal(p," CT ");*hex(p,s->lcd_contrast_raw,4)=0;
    p=literal(lines[7],"OUT ");p=hex(p,s->output_route_raw,2);
    p=literal(p," G ");p=hex(p,s->output_contrast_raw,8);
    p=literal(p," B ");*hex(p,s->output_brightness_raw,8)=0;
    return true;
}

bool gf1_diag_format(const gf1_probe_snapshot *s,char lines[GF1_DIAG_LINES][GF1_DIAG_COLS+1]){
    return s && s->state==1u && s->app_mode==1u && gf1_diag_format_raw(s,lines);
}
void gf1_diag_status(uint32_t state,uint32_t app,uint32_t raw,
                     gf1_probe_observation result,char out[GF1_DIAG_COLS+1]){
    char *p=literal(out,"D61 S ");p=hex(p,state,8);
    p=literal(p," A ");p=hex(p,app,2);
    p=literal(p," FB ");p=hex(p,raw,8);
    *literal(p,result==GF1_PROBE_MATCHING?" MATCH":result==GF1_PROBE_CHANGING?" CHANGING":" READ FAIL")=0;
}
