/* SPDX-License-Identifier: MIT
 * Fixed-size ASCII diagnostic lines using raw hexadecimal firmware codes.
 */
#ifndef GF1_DIAG_TEXT_H
#define GF1_DIAG_TEXT_H
#include "gf1_preview_probe.h"
#define GF1_DIAG_LINES 8u
#define GF1_DIAG_COLS  55u
/* Return false if not eligible for the diagnostic overlay. */
bool gf1_diag_format(const gf1_probe_snapshot *s, char lines[GF1_DIAG_LINES][GF1_DIAG_COLS+1]);
/* Observational menu/status text; not an exposure control API. */
bool gf1_diag_format_raw(const gf1_probe_snapshot *s, char lines[GF1_DIAG_LINES][GF1_DIAG_COLS+1]);
void gf1_diag_status(uint32_t state,uint32_t app,uint32_t raw,
                     gf1_probe_observation result,char out[GF1_DIAG_COLS+1]);
#endif
