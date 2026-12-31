/* SPDX-License-Identifier: MIT */
#include "gf1_diag_text.h"
#include "gf1_diag_target.h"
#include "gf1_diag_fb.h"
#include "gf1_v122_preview_map.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void){
    gf1_probe_snapshot s={.state=1,.app_mode=1,.shooting_mode=0x12,
      .submode=0,.movie_flag=0,.preview_flags=0x40,.preview_submode=1,
      .preview_indicator=2,.preview_cmd_active=1,.exposure={5,0xfedc,0x1234},
      .feedback_valid_raw=1, .m_assist_raw=1, .feedback={0,1,2,3,4,5,6},
      .meter_feedback_raw=0xfffd,.meter_ui_raw=0xfd,.lcd_brightness_raw=3,
      .lcd_contrast_raw=3,.output_route_raw=1,.output_contrast_raw=80,.output_brightness_raw=0x1ff,
      .isp_requested=2,.isp_applied=1,.isp_pipeline=0x12345678};
    char lines[GF1_DIAG_LINES][GF1_DIAG_COLS+1];
    assert(gf1_diag_format(&s,lines));
    assert(!strcmp(lines[0],"DIAG MODE 12 SUB 00 MOV 00"));
    assert(!strcmp(lines[1],"ISO 0005 TV FEDC AV 1234"));
    assert(!strcmp(lines[2],"PREVIEW 1 SUB 01 UI 02 CMD 01"));
    assert(!strcmp(lines[3],"REQ 00000002 AP 00000001 PIPE 12345678"));
    assert(!strcmp(lines[4],"FB 00000001 AM 01 8E 0000 90 0001"));
    assert(!strcmp(lines[5],"92 0002 94 0003 96 0004 9A 0005 A4 0006"));
    assert(!strcmp(lines[6],"METER FFFD UI FD BR 0003 CT 0003"));
    assert(!strcmp(lines[7],"OUT 01 G 00000050 B 000001FF"));
    assert(gf1_diag_allowed_read(GF1_AP_METER_FEEDBACK_ADDR,2));
    assert(gf1_diag_allowed_read(GF1_AP_OUTPUT_CONTRAST_ADDR,4));
    assert(!gf1_diag_allowed_read(GF1_AP_OUTPUT_CONTRAST_ADDR,2));
    assert(!gf1_diag_allowed_read(0x9c000f10u,2)); /* no MMIO */
    assert(!gf1_diag_allowed_read(0x9c000f18u,2));
    assert(gf1_diag_allowed_read(GF1_AP_FB_VALID_RAW_ADDR,4));
    assert(gf1_diag_allowed_read(GF1_AP_FB_94_ADDR,2));
    assert(!gf1_diag_allowed_read(GF1_AP_FB_94_ADDR,4));
    assert(!gf1_diag_allowed_read(GF1_AP_FB_94_ADDR+1,2));
    for(unsigned i=0;i<GF1_DIAG_LINES;i++) assert(strlen(lines[i])<=GF1_DIAG_COLS);
    char status[GF1_DIAG_COLS+1];
    gf1_diag_status(0x27,1,0x1064d000,GF1_PROBE_CHANGING,status);
    assert(!strcmp(status,"D61 S 00000027 A 01 FB 1064D000 CHANGING"));
    gf1_diag_status(1,1,0x106cb900,GF1_PROBE_READ_FAILED,status);
    assert(!strcmp(status,"D61 S 00000001 A 01 FB 106CB900 READ FAIL"));
    uint32_t fb=0;
    assert(gf1_diag_fb_address(0x1064d000,360,360,240,&fb)&&fb==0xb464d000);
    assert(gf1_diag_fb_address(0x106cb900,384,360,240,&fb)&&fb==0xb46cb900);
    assert(gf1_diag_fb_address(0x7464d000,360,360,240,&fb)&&fb==0xb464d000);
    assert(gf1_diag_fb_address(0xb464d000,360,360,240,&fb)&&fb==0xb464d000);
    assert(!gf1_diag_fb_address(0x1064d001,360,360,240,&fb));
    assert(!gf1_diag_fb_address(0xbfffffff,360,360,240,&fb));
    assert(!gf1_diag_fb_address(0xbbfff000,360,360,240,&fb));
    assert(!gf1_diag_fb_address(0,360,360,240,&fb));
    assert(!gf1_diag_fb_address(0x1064d000,359,360,240,&fb));
    assert(!gf1_diag_fb_address(0x1064d000,4097,360,240,&fb));
    assert(!gf1_diag_fb_address(0x1064d000,360,320,240,&fb));
    assert(gf1_diag_fb_address(0x1064d000,384,361,240,&fb)&&fb==0xb464d000);
    assert(gf1_diag_fb_address(0x106cb900,384,361,240,&fb)&&fb==0xb46cb900);
    assert(gf1_diag_live_fb_address(0x1064d000,384,361,240,&fb)&&fb==0xb464d000);
    assert(gf1_diag_live_fb_address(0x106cb900,384,361,240,&fb)&&fb==0xb46cb900);
    assert(!gf1_diag_live_fb_address(0x1064d000,360,361,240,&fb));
    assert(!gf1_diag_live_fb_address(0x1064d000,384,362,240,&fb));
    assert(!gf1_diag_live_fb_address(0x7464d004,384,361,240,&fb));
    assert(!gf1_diag_fb_address(0x1064d000,360,360,241,&fb));
    assert(!gf1_diag_fb_address(0x1064d000,360,360,240,NULL));
    s.state=0x27; assert(!gf1_diag_format(&s,lines)); assert(gf1_diag_format_raw(&s,lines));
    s.state=0x101; assert(!gf1_diag_format(&s,lines));
    s.state=1;s.app_mode=2;assert(!gf1_diag_format(&s,lines));
    assert(gf1_diag_allowed_read(GF1_AP_UI_STATE_ADDR,4));
    assert(!gf1_diag_allowed_read(GF1_AP_UI_STATE_ADDR,1));
    assert(gf1_diag_allowed_read(GF1_AP_ISO_CODE_CANDIDATE,1));
    assert(!gf1_diag_allowed_read(GF1_AP_ISO_CODE_CANDIDATE,2));
    assert(gf1_diag_allowed_read(GF1_AP_AV_CODE_ADDR,2));
    assert(!gf1_diag_allowed_read(GF1_AP_AV_CODE_ADDR+1,2));
    assert(!gf1_diag_allowed_read(GF1_AP_ISP_REQUESTED_ADDR,8));
    assert(!gf1_diag_allowed_read(0x40000000,4));
    uint8_t b[4]={0};assert(!gf1_diag_target_read(NULL,GF1_AP_UI_STATE_ADDR,b,4));
    puts("GF1 diagnostic text and field whitelist: all host assertions passed");
}
