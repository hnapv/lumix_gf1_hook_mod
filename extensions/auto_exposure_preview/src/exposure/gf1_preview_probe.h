/* SPDX-License-Identifier: MIT
 * Read-only diagnostic data collection. No firmware calls or writes.
 * Candidate field semantics still require correlation on real hardware.
 */
#ifndef GF1_PREVIEW_PROBE_H
#define GF1_PREVIEW_PROBE_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "ap_controller.h"
#include "gf1_v122_preview_map.h"

typedef bool (*gf1_probe_read)(void *opaque, uint32_t addr, uint8_t *out, size_t n);

typedef struct {
    uint32_t state, app_mode;
    uint32_t isp_requested, isp_applied, isp_pipeline;
    uint8_t shooting_mode, submode, movie_flag;
    uint8_t preview_submode, preview_indicator, preview_cmd_active;
    uint16_t preview_flags;
    uint32_t feedback_valid_raw;
    uint16_t feedback[GF1_AP_FB_FIELD_COUNT];
    uint8_t m_assist_raw, meter_ui_raw, output_route_raw;
    uint16_t meter_feedback_raw, lcd_brightness_raw, lcd_contrast_raw;
    uint32_t output_contrast_raw, output_brightness_raw;
    ap_exposure exposure;
} gf1_probe_snapshot;

/* Returns false on failed or inconsistent reads. Never changes the output
 * on failure. Intended for a verified UI-task context or a host memory mock;
 * two matching snapshots reduce torn observations, not an atomicity guarantee.
 */
bool gf1_probe_capture(gf1_probe_read read, void *opaque, gf1_probe_snapshot *out);

/* For on-screen diagnostic observation ONLY. A changing sample is displayed
 * with an explicit warning, and must never drive exposure-control logic.
 * On read failure the output is untouched. Matching is not atomicity. */
typedef enum {
    GF1_PROBE_READ_FAILED=0, GF1_PROBE_MATCHING=1, GF1_PROBE_CHANGING=2
} gf1_probe_observation;
gf1_probe_observation gf1_probe_observe(gf1_probe_read read, void *opaque,
                                        gf1_probe_snapshot *out);

/* Only a diagnostic label, NOT an authorization for native activation.
 * No AF, capture, lens, flash or power-state checks are performed here. */
bool gf1_probe_candidate_manual(const gf1_probe_snapshot *s);
bool gf1_probe_native_active(const gf1_probe_snapshot *s);
#endif
