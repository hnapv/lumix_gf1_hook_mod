/* Auto exposure research overlay, intentionally enabled ONLY in the
 * diagnostic SD payload. Existing Film Hook menu takes precedence.
 * Only draw to the same inactive framebuffer as upstream.
 */
static void ap_diag_draw(void) {
    gf1_probe_snapshot snapshot;
    if (!gf1_probe_capture(gf1_diag_target_read, 0, &snapshot)) return;
    if (snapshot.state != 1u || snapshot.app_mode != 1u) return;
    if (fw_osd_get_width() != 360u || fw_osd_get_height() != 240u) return;
    uint32_t stride = fw_osd_get_stride();
    uint32_t address = fw_osd_get_fb(0u, 0u);
    if (address >= 0x74000000u && address <= 0x7BFFFFFFu)
        address = (address & 0x0FFFFFFFu) | 0xB4000000u;
    if (stride < 360u || stride > 4096u ||
        address < 0xB4000000u || address > 0xBC000000u - 240u * stride) return;
    char lines[GF1_DIAG_LINES][GF1_DIAG_COLS + 1u];
    if (!gf1_diag_format(&snapshot, lines)) return;
    uint8_t *fb = (uint8_t *)(uintptr_t)address;
    /* A bounded 360 x 42 panel, nowhere else. No force-redraw/timer
     * calls from the OSD task, and no preview/control calls. */
    fill_rect(fb, stride, 0, 72, 360, 42, CLUT_BLACK);
    for (unsigned i = 0; i < GF1_DIAG_LINES; ++i)
        draw_text5x7_centered(fb, stride, 0, 360, 74 + (int)i * 10,
                             lines[i], (int)GF1_DIAG_COLS, CLUT_WHITE);
}
