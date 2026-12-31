/* SPDX-License-Identifier: MIT */
#include "smooth_exposure.h"

/* exp2(i/16), Q12. Interpolation is only on parameter changes.
 * Bounded +/-4 EV, no floating point, no heap, no sensor or capture access. */
static const uint16_t exp2_q12[17] = {
    4096u, 4277u, 4467u, 4664u, 4871u, 5087u, 5312u, 5547u, 5793u, 6049u, 6317u, 6597u, 6889u, 7194u, 7512u, 7845u, 8192u
};

static uint32_t gain_q12(int32_t x_q9) {
    int32_t whole = x_q9 / 512;
    int32_t remainder = x_q9 % 512;
    uint32_t idx, fraction, gain;
    if (remainder < 0) { --whole; remainder += 512; }
    idx = (uint32_t)remainder / 32u;
    fraction = (uint32_t)remainder % 32u;
    gain = exp2_q12[idx] +
        ((exp2_q12[idx + 1u] - exp2_q12[idx]) * fraction + 16u) / 32u;
    if (whole >= 0) return gain << (uint32_t)whole;
    return (gain + (1u << (uint32_t)(-whole - 1))) >> (uint32_t)(-whole);
}

static bool valid_apex(gf1_smooth_apex a) {
    /* Broad guard against unnormalized/sentinel data, not camera limits.
     * The hardware adapter must separately validate the original raw codes. */
    return a.av_q8 >= 0 && a.av_q8 <= 16 * 256 &&
           a.tv_q8 >= -16 * 256 && a.tv_q8 <= 24 * 256 &&
           a.sv_q8 >= 0 && a.sv_q8 <= 24 * 256;
}

static gf1_smooth_plan plan_for_delta(int32_t delta) {
    gf1_smooth_plan p;
    if (delta > GF1_SMOOTH_MAX_EV_Q8) delta = GF1_SMOOTH_MAX_EV_Q8;
    if (delta < -GF1_SMOOTH_MAX_EV_Q8) delta = -GF1_SMOOTH_MAX_EV_Q8;
    p.active = true;
    p.delta_ev_q8 = (int16_t)delta;
    p.linear_gain_q12 = gain_q12(delta * 2);
    p.encoded_gain_q12 = gain_q12(delta);
    return p;
}

gf1_smooth_plan gf1_smooth_make_plan(const gf1_smooth_sample *s) {
    gf1_smooth_plan p = {false, 0, GF1_SMOOTH_Q12_ONE, GF1_SMOOTH_Q12_ONE};
    int32_t delta;
    if (!s || (s->flags & GF1_SMOOTH_REQUIRED) != GF1_SMOOTH_REQUIRED ||
        (s->flags & ~GF1_SMOOTH_REQUIRED) != 0u ||
        s->reference_age_ms > GF1_SMOOTH_MAX_REFERENCE_AGE_MS ||
        !valid_apex(s->capture) || !valid_apex(s->live)) return p;
    /* Relative image exposure = Sv - Av - Tv. Recompute from fresh
     * source exposure, not from accumulated dial increments. */
    delta = (int32_t)s->capture.sv_q8 - s->live.sv_q8
          - ((int32_t)s->capture.av_q8 - s->live.av_q8)
          - ((int32_t)s->capture.tv_q8 - s->live.tv_q8);
    return plan_for_delta(delta);
}

gf1_smooth_plan gf1_smooth_meter_plan(const gf1_smooth_meter_sample *s) {
    gf1_smooth_plan p = {false, 0, GF1_SMOOTH_Q12_ONE, GF1_SMOOTH_Q12_ONE};
    int32_t thirds, delta;
    if (!s || s->flags != GF1_SMOOTH_REQUIRED ||
        s->reference_age_ms > GF1_SMOOTH_MAX_REFERENCE_AGE_MS ||
        (s->polarity != GF1_METER_POSITIVE_BRIGHTENS &&
         s->polarity != GF1_METER_POSITIVE_DARKENS)) return p;
    /* Accept only sign-extended, in-range signed meter values; reject
     * stale/raw producer-UI disagreement, unsigned zero-extended negatives,
     * sentinel values, and out-of-scale results. Equal is not proof of age. */
    thirds = s->meter_feedback_raw;
    if (thirds >= 32768) thirds -= 65536;
    if (thirds < -9 || thirds > 9 ||
        (uint8_t)s->meter_feedback_raw != s->meter_ui_raw) return p;
    delta = thirds * (int32_t)s->polarity * 256;
    delta = (delta >= 0 ? delta + 1 : delta - 1) / 3;
    return plan_for_delta(delta);
}

bool gf1_smooth_plan_changed(const gf1_smooth_plan *previous,
                             const gf1_smooth_plan *next) {
    if (!next) return false;
    return !previous || previous->active != next->active ||
           previous->delta_ev_q8 != next->delta_ev_q8 ||
           previous->linear_gain_q12 != next->linear_gain_q12 ||
           previous->encoded_gain_q12 != next->encoded_gain_q12;
}

void gf1_smooth_luma_lut(const gf1_smooth_plan *p, bool full_range,
                         uint8_t table[256]) {
    uint32_t i, lo = full_range ? 0u : 16u, hi = full_range ? 255u : 235u;
    uint32_t gain = p && p->active ? p->encoded_gain_q12 : GF1_SMOOTH_Q12_ONE;
    if (!table) return;
    /* Treat arbitrary/out-of-contract plans as bypass. */
    if (gain < 1024u || gain > 16384u) gain = GF1_SMOOTH_Q12_ONE;
    for (i = 0; i < 256u; ++i) {
        uint32_t y = i;
        if (i >= lo && i <= hi) {
            y = lo + (((i - lo) * gain + GF1_SMOOTH_Q12_ONE / 2u) >> 12);
            if (y > hi) y = hi;
        }
        table[i] = (uint8_t)y;
    }
}
