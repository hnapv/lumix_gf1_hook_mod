/* SPDX-License-Identifier: MIT
 *
 * Read-only reverse-engineering map (GF1__122.bin SHA-256 verified).
 * These are research addresses, NOT a verified callable platform adapter.
 * Do not blindly call these addresses from C or an ISR. The stock firmware
 * uses a distinct caller-frame ABI and explicit UI-task sequencing.
 */
#ifndef GF1_V122_PREVIEW_MAP_H
#define GF1_V122_PREVIEW_MAP_H
#define GF1_AP_UI_STATE_ADDR           0x741211B8u /* u32 */
#define GF1_AP_APP_MODE_ADDR           0x741211C0u /* u32 */
#define GF1_AP_LIVE_VIEW_STATE         0x01u
#define GF1_AP_LV_HANDLER_RAM_SLOT     0x741211D4u
#define GF1_AP_LV_HANDLER_ORIG         0x4003F960u
#define GF1_AP_SHOOTING_MODE_CANDIDATE 0x7412E7F4u
#define GF1_AP_SHOOTING_SUBMODE_ADDR   0x7412E7F5u
/* Strong static candidates: rear dial table maps 0x10 to Av, 0x11 to Tv,
 * 0x12 to both. Validate the dial/field mapping on a real camera. */
#define GF1_AP_M_MODE_CANDIDATE        0x12u
#define GF1_AP_MOVIE_FLAG_CANDIDATE    0x7412FA5Bu
#define GF1_AP_AV_CODE_ADDR            0x7412FAA0u
#define GF1_AP_TV_CODE_ADDR            0x7412FAA2u
#define GF1_AP_ISO_CODE_CANDIDATE      0x7412F992u
#define GF1_AP_TV_BULB_CANDIDATE       0x4000u
#define GF1_AP_PREVIEW_MSG_START       0x1320Au
#define GF1_AP_PREVIEW_MSG_END         0x1320Bu
/* Native downstream task observations; NOT safe targets for writes. */
#define GF1_AP_ISP_REQUESTED_ADDR      0x74278FACu /* u32 0/1/2 */
#define GF1_AP_ISP_APPLIED_ADDR        0x74278FA8u /* u32 0/1/2 */
#define GF1_AP_ISP_PIPELINE_ADDR       0x74275B04u /* u32 pipeline state */

/* Confirmed through key table entries and stock machine-code call sites. */
#define GF1_AP_PREVIEW_BUTTON_MASK     0x80u
#define GF1_AP_DISPLAY_BUTTON_MASK     0x40u
#define GF1_AP_PREVIEW_KEY_HANDLER     0x40026573u
#define GF1_AP_DISPLAY_KEY_HANDLER     0x4002644Au
#define GF1_AP_PREVIEW_ENTER_CANDIDATE 0x4001FDDEu
#define GF1_AP_PREVIEW_TOGGLE_TV       0x4001FE28u
#define GF1_AP_PREVIEW_EXIT_CANDIDATE  0x4001FE66u
#define GF1_AP_PREVIEW_QUERY           0x4001FE7Eu
#define GF1_AP_PREVIEW_CMD_START       0x40031574u
#define GF1_AP_PREVIEW_CMD_END         0x400315BCu
/* Observed storage: bit 0x40 of 0x74132F60; submode 0/1 at 0x7412119F;
 * UI indicator 0/1/2 at 0x7412E942; command-active byte at 0x74133161. */
#define GF1_AP_PREVIEW_FLAGS_ADDR      0x74132F60u
#define GF1_AP_PREVIEW_ACTIVE_MASK     0x40u
#define GF1_AP_PREVIEW_TV_MODE_ADDR    0x7412119Fu
#define GF1_AP_PREVIEW_INDICATOR_ADDR  0x7412E942u
#define GF1_AP_PREVIEW_CMD_ACTIVE_ADDR 0x74133161u

/* Image-task feedback block copied to UI at 0x4001D3D2/0x7BC46A98.
 * Exact locations and widths, not decoded EV values or freshness signals. */
#define GF1_AP_FB_VALID_RAW_ADDR       0x74132B88u /* u32 */
#define GF1_AP_FB_8E_ADDR              0x74132B8Eu /* u16 */
#define GF1_AP_FB_90_ADDR              0x74132B90u
#define GF1_AP_FB_92_ADDR              0x74132B92u
#define GF1_AP_FB_94_ADDR              0x74132B94u
#define GF1_AP_FB_96_ADDR              0x74132B96u
#define GF1_AP_FB_9A_ADDR              0x74132B9Au
#define GF1_AP_FB_A4_ADDR              0x74132BA4u
#define GF1_AP_M_ASSIST_RAW_ADDR       0x7412E881u /* u8 */
#define GF1_AP_FB_FIELD_COUNT          7u

/* dev.5: separate exposure-feedback block and display driver shadows.
 * Signed thirds-of-stop meter candidate (polarity / freshness unverified).
 * The LCD controls are raw RAM mirrors; never read or write MMIO here. */
#define GF1_AP_METER_FEEDBACK_ADDR      0x74132BB4u /* u16, sign-extended i8 */
#define GF1_AP_METER_UI_ADDR            0x7412E87Cu /* u8 */
#define GF1_AP_LCD_BRIGHTNESS_ADDR      0x7400BCC6u /* u16, menu index */
#define GF1_AP_LCD_CONTRAST_ADDR        0x7400BCF4u /* u16, menu index */
#define GF1_AP_OUTPUT_ROUTE_ADDR        0x7412C340u /* u8 */
#define GF1_AP_OUTPUT_CONTRAST_ADDR     0x742BC790u /* u32 shadow */
#define GF1_AP_OUTPUT_BRIGHTNESS_ADDR   0x742BC7ECu /* u32 shadow */

/* Static evidence only: no address is authorized for writes or calls. */
#endif
