/* SPDX-License-Identifier: MIT */
#ifndef GF1_DIAG_TARGET_H
#define GF1_DIAG_TARGET_H
#include "gf1_preview_probe.h"
/* Read only the explicitly listed v1.22 fields, in their native widths. */
bool gf1_diag_allowed_read(uint32_t addr,size_t n);
bool gf1_diag_target_read(void *unused,uint32_t addr,uint8_t *out,size_t n);
#endif
