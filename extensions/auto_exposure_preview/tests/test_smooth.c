/* SPDX-License-Identifier: MIT */
#include "smooth_exposure.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static gf1_smooth_sample baseline(void) {
    gf1_smooth_sample s = {{3*256, 6*256, 5*256}, {3*256, 6*256, 5*256},
                           GF1_SMOOTH_REQUIRED, 10};
    return s;
}
static void identity(gf1_smooth_plan p) {
    assert(!p.active && p.delta_ev_q8 == 0);
    assert(p.linear_gain_q12 == 4096 && p.encoded_gain_q12 == 4096);
}
int main(void) {
    gf1_smooth_sample s = baseline();
    gf1_smooth_plan p = gf1_smooth_make_plan(&s), old = p;
    uint8_t lut[256];
    unsigned i;
    int ev;
    assert(p.active && p.delta_ev_q8 == 0 && p.linear_gain_q12 == 4096);
    assert(!gf1_smooth_plan_changed(&p, &old));
    gf1_smooth_luma_lut(&p, false, lut);
    for (i = 0; i < 256; ++i) assert(lut[i] == i);
    s.capture.sv_q8 += 256; /* ISO doubled */
    p = gf1_smooth_make_plan(&s);
    assert(p.delta_ev_q8 == 256 && p.linear_gain_q12 == 8192);
    assert(gf1_smooth_plan_changed(&old, &p));
    gf1_smooth_luma_lut(&p, false, lut);
    assert(lut[16] == 16 && lut[235] == 235 && lut[100] > 100);
    assert(lut[15] == 15 && lut[236] == 236);
    s.capture.tv_q8 += 256; /* shutter twice as fast -> cancels ISO */
    p = gf1_smooth_make_plan(&s);
    assert(p.delta_ev_q8 == 0);
    s.capture.av_q8 += 256; /* aperture closed one stop */
    p = gf1_smooth_make_plan(&s);
    assert(p.delta_ev_q8 == -256 && p.linear_gain_q12 == 2048);
    gf1_smooth_luma_lut(&p, true, lut);
    assert(lut[128] < 128 && lut[0] == 0);
    s.live.tv_q8 += 256; /* new source exposure -> must recompute */
    assert(gf1_smooth_make_plan(&s).delta_ev_q8 == 0);
    s.capture.sv_q8 += 8*256;
    assert(gf1_smooth_make_plan(&s).delta_ev_q8 == 1024);
    s = baseline();
    s.capture.tv_q8 += 8*256;
    assert(gf1_smooth_make_plan(&s).delta_ev_q8 == -1024);
    s = baseline();
    for (i = 0; i < 4; ++i) {
        s.flags = GF1_SMOOTH_REQUIRED & ~(1u << i);
        identity(gf1_smooth_make_plan(&s));
    }
    s.flags = GF1_SMOOTH_REQUIRED | GF1_SMOOTH_BLOCKED;
    identity(gf1_smooth_make_plan(&s));
    s.flags = GF1_SMOOTH_REQUIRED | (1u << 30);
    identity(gf1_smooth_make_plan(&s));
    s = baseline();
    s.reference_age_ms = 251;
    identity(gf1_smooth_make_plan(&s));
    s.reference_age_ms = 250;
    assert(gf1_smooth_make_plan(&s).active);
    s.capture.av_q8 = -1;
    identity(gf1_smooth_make_plan(&s));
    identity(gf1_smooth_make_plan(NULL));
    /* Exhaustive EV sweep: both gain domains, all 256 LUT entries, bounds,
     * monotonicity, and fixed-point error against a double-precision reference. */
    s = baseline();
    old = gf1_smooth_make_plan(&s);
    for (ev = -1024; ev <= 1024; ++ev) {
        double exact = 4096.0 * pow(2.0, ev / 256.0);
        double exact_encoded = 4096.0 * pow(2.0, ev / 512.0);
        s.capture.tv_q8 = (int16_t)(s.live.tv_q8 - ev);
        p = gf1_smooth_make_plan(&s);
        assert(p.active && p.delta_ev_q8 == ev);
        assert(fabs(p.linear_gain_q12/exact - 1) < 0.004);
        assert(fabs(p.encoded_gain_q12/exact_encoded - 1) < 0.004);
        if (ev != -1024) assert(p.linear_gain_q12 >= old.linear_gain_q12);
        old = p;
        for (unsigned range = 0; range < 2; ++range) {
            gf1_smooth_luma_lut(&p, range != 0, lut);
            for (i = 1; i < 256; ++i) {
                assert(lut[i] >= lut[i-1]);
            }
        }
    }
    p = gf1_smooth_make_plan(NULL);
    gf1_smooth_luma_lut(&p, false, lut);
    for (i = 0; i < 256; ++i) assert(lut[i] == i);
    /* Static meter-candidate adapter: calibration and freshness required. */
    gf1_smooth_meter_sample meter = {GF1_SMOOTH_REQUIRED, 10, 3, 3,
                                     GF1_METER_UNCALIBRATED};
    identity(gf1_smooth_meter_plan(&meter));
    meter.polarity = GF1_METER_POSITIVE_BRIGHTENS;
    for (int sign = -1; sign <= 1; sign += 2) {
        meter.polarity = (gf1_smooth_meter_polarity)sign;
        for (int third = -9; third <= 9; ++third) {
            meter.meter_feedback_raw = (uint16_t)third;
            meter.meter_ui_raw = (uint8_t)third;
            p = gf1_smooth_meter_plan(&meter);
            assert(p.active && abs(p.delta_ev_q8 - third*sign*256/3) <= 1);
            assert(fabs(p.linear_gain_q12 / (4096.0 * pow(2.0, third*sign/3.0)) - 1) < 0.005);
        }
    }
    /* D63 real-camera frames: 1/160 -> 1/400 -> 1/500; ISO 800 -> 200
     * clips at -9. Host-only fixture: hardware freshness and display
     * ownership are synthetic prerequisites, not proven by the video. */
    static const uint16_t observed[] = {0xffff,0xfffb,0xfffa,0xfff7};
    static const int16_t expected_q8[] = {-85,-427,-512,-768};
    meter.polarity = GF1_METER_POSITIVE_BRIGHTENS;
    for (i=0; i<sizeof(observed)/sizeof(observed[0]); ++i) {
        meter.meter_feedback_raw=observed[i];
        meter.meter_ui_raw=(uint8_t)observed[i];
        p=gf1_smooth_meter_plan(&meter);
        assert(p.active && p.delta_ev_q8==expected_q8[i]);
        assert(p.linear_gain_q12 < GF1_SMOOTH_Q12_ONE);
        if (i) assert(p.linear_gain_q12 < old.linear_gain_q12);
        old=p;
    }
    /* Never remove the display-only guard simply because the meter
     * matches real-camera observations. */
    meter.flags &= ~GF1_SMOOTH_DISPLAY_ONLY_PROVEN;
    identity(gf1_smooth_meter_plan(&meter));
    meter.flags = GF1_SMOOTH_REQUIRED;
    meter.polarity = GF1_METER_POSITIVE_BRIGHTENS;
    meter.meter_feedback_raw=0x00fd;meter.meter_ui_raw=0xfd;
    identity(gf1_smooth_meter_plan(&meter));
    meter.meter_feedback_raw=0xfffd;meter.meter_ui_raw=0xfd;
    assert(gf1_smooth_meter_plan(&meter).delta_ev_q8 == -256);
    meter.meter_ui_raw=0xfa;identity(gf1_smooth_meter_plan(&meter));
    meter.meter_ui_raw=0xfd;meter.reference_age_ms=251;
    identity(gf1_smooth_meter_plan(&meter));
    meter.reference_age_ms=10;meter.flags &= ~GF1_SMOOTH_DISPLAY_ONLY_PROVEN;
    identity(gf1_smooth_meter_plan(&meter));
    identity(gf1_smooth_meter_plan(NULL));
    puts("smooth exposure: 2049 EV cases, both LUT domains, guards and transitions passed");
    return 0;
}
