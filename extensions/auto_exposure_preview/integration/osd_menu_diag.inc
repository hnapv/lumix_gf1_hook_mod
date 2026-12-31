/* Runs only inside the original menu paint, when NO FILM is selected.
 * No new frame hook, no panel outside title, no refresh, no key changes. */
static int ap_diag_menu_title(uint8_t *fb, uint32_t stride, int sw, unsigned buf_idx) {
    unsigned sh = fw_osd_get_height();
    /* Use the existing menu renderer's buffer and dimensions; never guess
     * another RAM address. Ensure three text rows fit inside its title. */
    if (sw < GF1_MENU_DIAG_COLS * 6 || sh < HOOK_Y + 26 ||
        stride < (unsigned)sw || stride > 4096u ||
        (uintptr_t)fb < 0xB4000000u ||
        (uintptr_t)fb > 0xBC000000u - (HOOK_Y + 26u) * stride)
        return 0;
    gf1_menu_metrics v;
    v.state = *(const volatile uint32_t *)(uintptr_t)GF1_AP_UI_STATE_ADDR;
    v.app = fw_get_app_mode();
    v.raw = fw_osd_get_fb(buf_idx, 0u);
    v.stride = stride;
    v.width = (uint16_t)sw;
    v.height = (uint16_t)sh;
    uint32_t alias;
    v.guard = gf1_diag_fb_address(v.raw, stride, v.width, v.height, &alias);
    v.mode = *(const volatile uint8_t *)(uintptr_t)GF1_AP_SHOOTING_MODE_CANDIDATE;
    v.iso = *(const volatile uint8_t *)(uintptr_t)GF1_AP_ISO_CODE_CANDIDATE;
    v.tv = *(const volatile uint16_t *)(uintptr_t)GF1_AP_TV_CODE_ADDR;
    v.av = *(const volatile uint16_t *)(uintptr_t)GF1_AP_AV_CODE_ADDR;
    v.meter = *(const volatile uint16_t *)(uintptr_t)GF1_AP_METER_FEEDBACK_ADDR;
    v.meter_ui = *(const volatile uint8_t *)(uintptr_t)GF1_AP_METER_UI_ADDR;
    char lines[GF1_MENU_DIAG_ROWS][GF1_MENU_DIAG_COLS + 1];
    gf1_menu_format(&v, lines);
    for (int i = 0; i < GF1_MENU_DIAG_ROWS; ++i)
        draw_text5x7_centered(fb, stride, 0, sw, HOOK_Y + 2 + i * 8,
                             lines[i], GF1_MENU_DIAG_COLS, CLUT_WHITE);
    return 1;
}
