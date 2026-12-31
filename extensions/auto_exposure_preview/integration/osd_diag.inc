/* dev.6.1 diagnostic overlay; no extra callback, timer, refresh or exposure
 * writes. Keep the original renderer and its state machine intact. */
static void ap_diag_draw(unsigned menu_open) {
    /* Use the exact same record-mode state restriction as dev.6 except when
     * the upstream Film Hook already owns the live-view OSD. */
    uint32_t app=*(const volatile uint32_t *)(uintptr_t)GF1_AP_APP_MODE_ADDR;
    uint32_t state=*(const volatile uint32_t *)(uintptr_t)GF1_AP_UI_STATE_ADDR;
    if (app!=1u || (menu_open ? state!=0x27u : state!=1u)) return;
    uint32_t width=fw_osd_get_width(), height=fw_osd_get_height();
    uint32_t stride=fw_osd_get_stride(), raw=fw_osd_get_fb(0u,0u), address;
    if (!gf1_diag_fb_address(raw,stride,width,height,&address)) return;
    gf1_probe_snapshot snapshot;
    gf1_probe_observation result=gf1_probe_observe(gf1_diag_target_read,0,&snapshot);
    /* Re-check mode after observation; do not paint across a UI transition. */
    if (*(const volatile uint32_t *)(uintptr_t)GF1_AP_APP_MODE_ADDR!=app ||
        *(const volatile uint32_t *)(uintptr_t)GF1_AP_UI_STATE_ADDR!=state) return;
    uint8_t *fb=(uint8_t *)(uintptr_t)address;
    const int y=menu_open ? 30 : 66; /* stop above the original menu band */
    char status[GF1_DIAG_COLS+1u];
    gf1_diag_status(state,app,raw,result,status);
    if (result==GF1_PROBE_READ_FAILED) {
        fill_rect(fb,stride,0,y,360,12,CLUT_BLACK);
        draw_text5x7_centered(fb,stride,0,360,y+2,status,GF1_DIAG_COLS,CLUT_WHITE);
        return;
    }
    if (snapshot.state!=state || snapshot.app_mode!=app) return;
    char lines[GF1_DIAG_LINES][GF1_DIAG_COLS+1u];
    if (!gf1_diag_format_raw(&snapshot,lines)) return;
    fill_rect(fb,stride,0,y,360,92,CLUT_BLACK);
    draw_text5x7_centered(fb,stride,0,360,y+2,status,GF1_DIAG_COLS,CLUT_WHITE);
    for (unsigned i=0;i<GF1_DIAG_LINES;++i)
        draw_text5x7_centered(fb,stride,0,360,y+12+(int)i*10,
                             lines[i],GF1_DIAG_COLS,CLUT_WHITE);
}
