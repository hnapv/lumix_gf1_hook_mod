/*
 * gf1_v122.h - Verified Panasonic Lumix DMC-GF1 firmware v1.22 platform addresses.
 *
 * Base image: stock GF1__122.bin deframed -> 0x800000 bytes @ VMA 0x40000000
 * Stock framed SHA-256: c100997454c731a79c22995376ef893af01c5fd562bfc15527b4bda02681b9b3
 */
#pragma once

/* ---- Memory Map ---------------------------------------------------------------------- */
#define GF1_VMA_BASE            0x40000000u  /* 8 MiB flash image in SDRAM               */
#define GF1_IMAGE_SIZE          0x00800000u
#define GF1_RAM_DATA_LO         0x74000000u
#define GF1_RAM_DATA_HI         0x74300000u

/* ---- Free Code Cave (all 0xFF in stock v1.22) ---------------------------------------- */
#define GF1_CAVE_START          0x404F0000u
#define GF1_CAVE_END            0x40510000u  /* 128 KB unused padding                    */

/* ---- Fonts & RAM Overlay ------------------------------------------------------------- */
#define GF1_FONT24_PTRS         0x4038E3BCu
#define GF1_FONT18_PTRS         0x403951D8u
#define GF1_OVERLAY_FLASH_START 0x40510000u  /* copied at boot -> RAM 0x7BC00000         */
#define GF1_OVERLAY_FLASH_END   0x406AB900u
#define GF1_OVERLAY_RAM_START   0x7BC00000u
#define GF1_OVERLAY_DELTA       0x3B6F0000u

/* ---- ISP Colour Pipeline & RAM-only Hook --------------------------------------------- */
#define GF1_PARAM_BLOCK         0x407F0000u
#define GF1_COLOUR_RAM_PATCH    0x7BC86289u  /* 5B RAM-only hook (orig: cd cd 0f f0 18)  */
#define GF1_colour_postproc_ram 0x7BC87256u
/* colour_rec (A2) offsets:
 *   +0x04 u8  saturation index (2 = neutral 128/128 = 1.00x)
 *   +0x08 ptr tone_curve (70B: 14B exp + 28*u16 LE, domain 16384 -> sum 512)
 *   +0x14 ptr matrix1_warm (16B)      +0x18 ptr matrix1_day  (16B)
 *   +0x1C ptr matrix2_warm (16B)      +0x20 ptr matrix2_day  (16B)
 *   +0x24 ptr hue_warm     (24B)      +0x28 ptr hue_day      (24B)
 *   +0x2C ptr extra_c1     (32B)      +0x30 ptr extra_c2     (32B)                      */

/* ---- UI State Machine, Q.MENU & Hardware Keys ---------------------------------------- */
#define GF1_UI_STATE_ADDR       0x741211B8u  /* u32 active UI screen state               */
#define GF1_APP_MODE_ADDR       0x741211C0u  /* u32 app mode (1 = Rec / Live View)       */
#define GF1_QMENU_ACTIVE_FLAG   0x7412E943u  /* u8  1 = Q.MENU open                      */
#define GF1_UI_KEY_MASK         0x74133084u  /* u32 live UI key bitmask (0x2000=Q.MENU)  */

#define GF1_HOOK_LV_FLASH       0x404D1E74u  /* state 0x01 Live View (LEFT UNTOUCHED!)   */
#define GF1_HOOK_QMENU_FLASH    0x404D1FA4u  /* state 0x27 Q.MENU handler: 0x4004BCDF    */
#define GF1_HOOK_QMENU_OPEN_FL  0x4004BC20u  /* 7B call 0x40020AF9 inside qmenu_open     */
#define GF1_HOOK_QMENU_OPEN_VMA 0x404F0040u  /* fixed vector slot in Flash SD-Loader     */

#define GF1_EV_KEY              0x0F000002u  /* key/dial press event                     */
#define GF1_EV_LV_ACTION        0x0F000003u
#define GF1_EV_TIMER            0x0F000006u  /* UI timer expired event (from 0x40022EE0) */
#define GF1_EV_HOOK_OPEN        0x0F0F4733u  /* internal SD-Loader -> Hook UI open event */

#define GF1_KEY_SHUTTER_S1      0x00000000u
#define GF1_KEY_SHUTTER_S2      0x00000001u
#define GF1_KEY_AFAE_LOCK       0x00000002u
#define GF1_KEY_LEFT            0x00000003u
#define GF1_KEY_RIGHT           0x00000004u
#define GF1_KEY_UP              0x00000005u
#define GF1_KEY_DOWN            0x00000006u
#define GF1_KEY_MENU_SET        0x00000007u
#define GF1_KEY_PLAYBACK        0x00000008u
#define GF1_KEY_DISP            0x00000009u
#define GF1_KEY_QMENU           0x0000000Bu
#define GF1_KEY_DIAL_CCW        0x0000000Fu
#define GF1_KEY_DIAL_CW         0x00000010u
#define GF1_KEY_DIAL_PUSH       0x00000013u
#define GF1_KEY_MOVIE_REC       0x00000014u

/* ---- Firmware Functions -------------------------------------------------------------- */
#define GF1_set_ui_mode_u16     0x40020AF9u
#define GF1_set_ui_state        0x4002229Du
#define GF1_get_app_mode        0x400222B4u
#define GF1_qmenu_close_restore 0x4003F884u
#define GF1_qmenu_handler_orig  0x4004BCDFu
#define GF1_osd_refresh         0x40019213u
#define GF1_cache_sync_hw       0x4010E403u
#define GF1_timer_cancel        0x4001C7EBu
#define GF1_timer_start         0x4001C800u
#define GF1_timer_expired       0x4001C84Eu
#define GF1_ui_timer_cb         0x40022EE0u
#define GF1_file_read_sd        0x401600F8u

/* ---- OSD Framebuffer & Post-Draw RAM Hook -------------------------------------------- */
#define GF1_osd_get_width       0x4007DAECu
#define GF1_osd_get_height      0x4007DAF5u
#define GF1_osd_get_fb_ram      0x7BC4723Fu
#define GF1_osd_get_stride_ram  0x7BC48A75u
#define GF1_OSD_POSTDRAW_PATCH  0x7BCAD9A5u  /* 6B RAM-only hook AFTER 0x400A1BA1 draw   */
#define GF1_OSD_FLIP_PATCH      GF1_OSD_POSTDRAW_PATCH

/* ---- Static Unused RAM Scratchpad Inside Overlay Tail (0 refs, boots 0xFF) ----------- */
#define GF1_HOOK_RAM_STATE      0x7BD92000u  /* 256 B: hook_state_t                      */
#define GF1_HOOK_RAM_LOOK       0x7BD92100u  /* 256 B: active 152 B colour payload       */
#define GF1_HOOK_RAM_LOOKS_BIN  0x7BD92200u  /* 16384 B: A:\GF1LOOKS.BIN cache (16160 B) */
#define GF1_HOOK_RAM_MOD        0x7BD96200u  /* 22016 B: A:\GF1HOOK.BIN (32B hdr + code) */
#define GF1_HOOK_RAM_MOD_CODE   0x7BD96220u  /* entry VMA of SD-loaded GF1HOOK.BIN       */
#define GF1_HOOK_RAM_MOD_MAX    0x00005600u  /* 22,016 B max file size (ends 0x7BD9B800) */
