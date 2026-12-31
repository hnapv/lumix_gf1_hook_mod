/* osd.h - Zero-tear double-buffered 360x240 8-bit CLUT Film Hook OSD for DMC-GF1.
 *
 * Palette indices extracted directly from GF1 v1.22's hardware OSD CLUT-8 table
 * @ Flash 0x407FB600 (EEPROM RAM 0x7400B2B4, loaded by 0x7BCAC081 -> 0x401925E5).
 */
#pragma once
#include <stdint.h>

#define CLUT_TRANSPARENT   0u   /* transparent (alpha=0)           */
#define CLUT_BLACK         1u   /* #010101 pure black              */
#define CLUT_WHITE         2u   /* #FFFFFF pure white              */
#define CLUT_DARK_BG      32u   /* #353535 deep charcoal bar bg    */
#define CLUT_CHARCOAL     60u   /* #414141 dark B&W canister       */
#define CLUT_BORDER_DIM  127u   /* #646464 muted gray / spool      */
#define CLUT_GRAY          4u   /* #A0A0A0 medium silver gray      */
#define CLUT_SILVER       15u   /* #D0D0D0 light silver (Ilford)   */
#define CLUT_CREAM        80u   /* #E4CE95 warm cream (Ektachrome) */
#define CLUT_KODAK_GOLD    6u   /* #E9C612 Kodak classic gold      */
#define CLUT_PORTRA_WARM  40u   /* #FDCF5F Kodak Portra amber      */
#define CLUT_EKTAR_ORG    87u   /* #CF5820 Kodak Ektar orange      */
#define CLUT_FUJI_GREEN   70u   /* #008917 Fujifilm classic green  */
#define CLUT_FUJI_MINT   108u   /* #319C58 Fujifilm emerald green  */
#define CLUT_TEAL         66u   /* #009C84 Eterna / Chrome teal    */
#define CLUT_AGFA_RED     88u   /* #C6281D Agfa / CineStill red    */
#define CLUT_RED_WARN     92u   /* #FB1F09 bright red warning      */
#define CLUT_CINE_BLUE     9u   /* #000DE3 CineStill 800T blue     */
#define CLUT_CINE_CYAN   106u   /* #0EA7D3 CineStill 50D cyan      */
#define CLUT_STEEL       112u   /* #435F75 Vision3 / Film Lab      */
#define CLUT_LOMO_PURPLE  89u   /* #B80964 Lomography purple       */

int  osd_install_flip_hook(void);
void osd_on_flip(void);
void osd_request_redraw(void);
void osd_clear_hook_band(void);
void osd_draw_hook(void);
void osd_draw_error_banner(uint8_t err_code);
