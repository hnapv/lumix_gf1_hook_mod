/* SPDX-License-Identifier: MIT */
#ifndef GF1_SMOOTH_EXPOSURE_H
#define GF1_SMOOTH_EXPOSURE_H
#include <stdbool.h>
#include <stdint.h>

/* Normalized APEX stops, Q8 (256 units = one stop).
 * Av = log2(f-number^2), Tv = log2(1 / exposure time), Sv = log2(ISO/3.125).
 * Capture and live values must use the same calibration. These are NOT raw GF1 codes. */
typedef struct {
    int16_t av_q8, tv_q8, sv_q8;
} gf1_smooth_apex;

enum {
    GF1_SMOOTH_ENABLED            = 1u << 0,
    GF1_SMOOTH_STILL_M_LIVE        = 1u << 1,
    GF1_SMOOTH_REFERENCE_VALID     = 1u << 2,
    GF1_SMOOTH_DISPLAY_ONLY_PROVEN = 1u << 3,
    GF1_SMOOTH_BLOCKED             = 1u << 4
};
#define GF1_SMOOTH_REQUIRED (GF1_SMOOTH_ENABLED | GF1_SMOOTH_STILL_M_LIVE | \
                             GF1_SMOOTH_REFERENCE_VALID | GF1_SMOOTH_DISPLAY_ONLY_PROVEN)
#define GF1_SMOOTH_MAX_EV_Q8 1024
#define GF1_SMOOTH_Q12_ONE 4096u
/* Initial research policy, not a measured GF1 AE refresh interval. */
#define GF1_SMOOTH_MAX_REFERENCE_AGE_MS 250u

typedef struct {
    gf1_smooth_apex capture, live;
    uint32_t flags;
    uint32_t reference_age_ms;
} gf1_smooth_sample;

typedef struct {
    bool active;
    int16_t delta_ev_q8;
    uint32_t linear_gain_q12;
    uint32_t encoded_gain_q12; /* gamma~2 approximation, not a calibrated tone curve */
} gf1_smooth_plan;

/* Pure calculation. Ineligible/stale/invalid input -> bypass (identity).
 * BLOCKED is mandatory for native Preview, shutter/AF/capture, flash, menu,
 * playback, movie, lens transitions, wake/sleep, and unknown states.
 * A future adapter must determine those conditions and prove reference
 * semantics and exclusive access to an LCD/EVF display stage. */
gf1_smooth_plan gf1_smooth_make_plan(const gf1_smooth_sample *sample);

/* The display-side meter candidate is a signed value in 1/3-stop units.
 * Polarity remains UNVERIFIED in actual GF1 hardware; require explicitly
 * calibrated sign plus valid matching UI/producer values, and a fresh
 * reference with DISPLAY_ONLY_PROVEN. Never use the clipped meter as a
 * precise exposure beyond +/-3 EV. Not connected to hardware. */
typedef enum {
    GF1_METER_UNCALIBRATED = 0,
    GF1_METER_POSITIVE_BRIGHTENS = 1,
    GF1_METER_POSITIVE_DARKENS = -1
} gf1_smooth_meter_polarity;
typedef struct {
    uint32_t flags, reference_age_ms;
    uint16_t meter_feedback_raw;
    uint8_t meter_ui_raw;
    gf1_smooth_meter_polarity polarity;
} gf1_smooth_meter_sample;
gf1_smooth_plan gf1_smooth_meter_plan(const gf1_smooth_meter_sample *sample);

/* Detect changed output; not an applied-state tracker. Future backend
 * must only mark the plan applied after an acknowledged safe commit. */
bool gf1_smooth_plan_changed(const gf1_smooth_plan *previous,
                             const gf1_smooth_plan *next);

/* Optional host/reference gamma-encoded 8-bit luma table. Generate only when
 * plan changes; no frame processing here. Preserve foot/headroom codes.
 * full_range = false selects Y' 16..235. Not a hardware register format. */
void gf1_smooth_luma_lut(const gf1_smooth_plan *plan, bool full_range,
                         uint8_t table[256]);
#endif
