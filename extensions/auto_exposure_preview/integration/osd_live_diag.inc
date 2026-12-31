/* dev.6.3: compact read-only panel in ordinary recording Live View.
 * Only existing post-draw call; menu renderer remains mutually exclusive.
 * No timer, forced refresh, scene gain, native preview or key injection. */
static void ap_diag_live(void) {
    if (*(const volatile uint32_t *)(uintptr_t)GF1_AP_APP_MODE_ADDR!=1u ||
        *(const volatile uint32_t *)(uintptr_t)GF1_AP_UI_STATE_ADDR!=1u ||
        *(const volatile uint8_t *)(uintptr_t)GF1_AP_MOVIE_FLAG_CANDIDATE!=0u)
        return;
    uint32_t sw=fw_osd_get_width(), sh=fw_osd_get_height();
    uint32_t stride=fw_osd_get_stride(), raw=fw_osd_get_fb(0u,0u), address;
    if (!gf1_diag_live_fb_address(raw,stride,sw,sh,&address)) return;
    gf1_live_metrics v;
    v.mode=*(const volatile uint8_t *)(uintptr_t)GF1_AP_SHOOTING_MODE_CANDIDATE;
    v.iso=*(const volatile uint8_t *)(uintptr_t)GF1_AP_ISO_CODE_CANDIDATE;
    v.tv=*(const volatile uint16_t *)(uintptr_t)GF1_AP_TV_CODE_ADDR;
    v.av=*(const volatile uint16_t *)(uintptr_t)GF1_AP_AV_CODE_ADDR;
    v.meter=*(const volatile uint16_t *)(uintptr_t)GF1_AP_METER_FEEDBACK_ADDR;
    v.meter_ui=*(const volatile uint8_t *)(uintptr_t)GF1_AP_METER_UI_ADDR;
    v.preview_flags=*(const volatile uint16_t *)(uintptr_t)GF1_AP_PREVIEW_FLAGS_ADDR;
    v.preview_submode=*(const volatile uint8_t *)(uintptr_t)GF1_AP_PREVIEW_TV_MODE_ADDR;
    v.preview_indicator=*(const volatile uint8_t *)(uintptr_t)GF1_AP_PREVIEW_INDICATOR_ADDR;
    v.route=*(const volatile uint8_t *)(uintptr_t)GF1_AP_OUTPUT_ROUTE_ADDR;
    v.contrast=*(const volatile uint32_t *)(uintptr_t)GF1_AP_OUTPUT_CONTRAST_ADDR;
    v.brightness=*(const volatile uint32_t *)(uintptr_t)GF1_AP_OUTPUT_BRIGHTNESS_ADDR;
    v.brightness_index=*(const volatile uint16_t *)(uintptr_t)GF1_AP_LCD_BRIGHTNESS_ADDR;
    v.contrast_index=*(const volatile uint16_t *)(uintptr_t)GF1_AP_LCD_CONTRAST_ADDR;
    char lines[GF1_LIVE_DIAG_ROWS][GF1_MENU_DIAG_COLS+1];
    gf1_live_format(&v,lines);
    /* Drop render if state, geometry, or the back buffer changed. */
    if (HOOK_STATE->hook_open ||
        *(const volatile uint32_t *)(uintptr_t)GF1_AP_APP_MODE_ADDR!=1u ||
        *(const volatile uint32_t *)(uintptr_t)GF1_AP_UI_STATE_ADDR!=1u ||
        *(const volatile uint8_t *)(uintptr_t)GF1_AP_MOVIE_FLAG_CANDIDATE!=0u ||
        fw_osd_get_width()!=sw || fw_osd_get_height()!=sh ||
        fw_osd_get_stride()!=stride || fw_osd_get_fb(0u,0u)!=raw) return;
    uint8_t *fb=(uint8_t *)(uintptr_t)address;
    /* Within observed 360/361x240 OSD. Avoid stock top icons and bottom meter;
     * panel is ~9k pixels, not the prior 33k-pixel rectangle. */
    const int bw=GF1_MENU_DIAG_COLS*6+8, x=((int)sw-bw)/2, y=30;
    fill_rect(fb,stride,x,y,bw,35,CLUT_BLACK);
    for (int i=0;i<GF1_LIVE_DIAG_ROWS;++i)
        draw_text5x7_centered(fb,stride,x,bw,y+2+i*8,
                             lines[i],GF1_MENU_DIAG_COLS,CLUT_WHITE);
}
