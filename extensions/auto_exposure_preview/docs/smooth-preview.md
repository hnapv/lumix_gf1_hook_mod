# Smooth Live View research (v1.1.0-dev.5)

**Update:** [dev.5 display and meter research](display-meter-research.md) identifies a more specific signed thirds-of-stop meter candidate and native display-control register path. The historical dev.4 feedback notes below remain for reference.

**Design and diagnostic, not a working camera feature or a flashable release.**

## Target behavior / decision
Use normal sensor timing and ordinary video readout in still-photo M mode.
Estimate the brightness the requested shot would have relative to the scene's
current live-view exposure. Apply the correction to a **display-only** gain/
tone stage (prefer hardware or an already existing scanout transform).
Do not turn on Panasonic's shutter-speed effect or emulate its keys.
Do not process every frame in a new CPU loop, alter the shutter cadence,
change the backlight, or modify the shared Film Hook color/video/JPEG tone
curve. Backlight changes are not exposure simulation and would dim overlays.

- M: ISO/aperture/shutter changes and scene-meter updates recompute the correction.
- P/A/S, movie, playback, menus, native Preview, AF/capture, lens/flash and
  sleep/wake transitions: bypass / stock behavior until guards are verified.
- No change to JPEG/RAW, exposure choices, film recipes or language patch.
- Allow native Preview on demand; brightness-only mode does not attempt
  to simulate true DOF or shutter-motion blur.

## New exact-binary evidence
The stock v1.22 image is validated by SHA-256 and its record/trailer checksums.
Static disassembly shows a feedback path from the image task to the UI:
- 0x7BC46933: producer accepts a structure; the branch at 0x7BC46970 copies
  a 32-byte block from offset 188 into 0x74275414 and sets mask 0x200 in
  0x7427561C.
- 0x4001D3D2 -> 0x7BC46A49: UI-side consumer copies that block on mask
  0x200 to offset 36 of the UI base 0x74132B64 = 0x74132B88.
- 0x4001D437..0x4001D4CB reads a nonzero/zero word at 0x74132B88, several
  halfwords (8E, 90, 92, 94, 96, 9A, A4), and passes data to routines
  0x400249CF and 0x400250FB. Some fields are exposure control/limit data;
  90/92 feed signed range comparisons and should not be assumed to be EV.
- 0x4001F1FC writes 0x7412E881 based on mode 0x12 and Tv != 0x4000.
  This flag is a candidate M-assistance indicator, **not a measured EV**.

The transport is real, but exact field semantics, units, validity/freshness,
and actual live exposure are not yet known. The diagnostic reads these
known-width UI fields only and does not consume the image-task update flag
or call firmware functions. It labels them FB/AM and raw hex suffixes.
The offline verifier checks five call targets and thirteen operand anchors
for this path against the exact stock image. It emits no firmware.

The native Preview request reaches pipeline-state storage at 0x74275B04
and this state is referenced in multiple image-processing routines, including
0x7BC56CD1 / 0x7BC56E68 / 0x7BC856D2. Those are not display-only controls.
The existing upstream color hook at 0x7BC86289 / 0x7BC87256 is deliberately
unchanged; exclusive LCD/EVF ownership has not been established.
A verified display-plane gain/CSC/LUT path is still the largest blocker.

## Exposure core
Use normalized APEX quantities, not raw firmware codes:
Av = log2(N^2), Tv = log2(1/t), Sv = log2(ISO/3.125).
The relative EV = (Sv_capture - Av_capture - Tv_capture) -
(Sv_live - Av_live - Tv_live).

Reference must describe the actual rendered live source, including its
effective gain/calibration; a stock meter offset alone is only a candidate
shortcut and must be calibrated against the LCD output. Recompute from fresh
samples, never accumulate dial increments. An equivalent explicit calibrated
meter-error input is acceptable in a future adapter.

The separate C module src/smooth/smooth_exposure.{c,h} implements:
- Q8 stop input, +/-4 EV clipping, Q12 gain with 17-entry fractional table.
- Linear gain 2^EV; for an encoded brightness stage an illustrative
  gamma~2 approximation 2^(EV/2), plus optional 8-bit luma LUT.
  The preferred actual backend is calibrated linear-light or hardware gain.
- No heap, floating point, hardware writes, or per-frame processing.
  LUT generation is bounded to 256 entries and needed only on output change.
- Fail closed for missing/invalid/stale references, unknown flags, unsupported
  modes or unverified display path. Identity bypass is returned; the future
  backend must actually restore stock gain and confirm completion.
- Initial 250 ms freshness bound and +/-4 EV are conservative prototype
  decisions, not measured GF1 limits. No hardware adapter sets the required
  DISPLAY_ONLY_PROVEN flag today. The core is not linked into the diagnostic.

Host tests sweep 2,049 EV values, two LUT domains, guard conditions, parameter
direction, combined settings and changing live reference. The fixed point
relative gain error is under 0.4% against the mathematical reference; this
does not mean the displayed brightness or color will be within 0.4%.

## Hardware correlation plan and acceptance
1. Using the diagnostic-only SD payload after review on an already-compatible
   Film Hook installation, record M at a fixed composition and fixed light;
   separately sweep ISO, Tv and Av exactly one stop. Include physical settings,
   stock exposure scale and raw eight lines in the footage. Then hold all settings
   fixed and change light/composition. Observe which raw fields track settings
   vs scene/meter changes. Repeat in A/S, native Preview off/on and AF.
2. Decode the units and actual live source gain, locate a display-exclusive
   hardware stage and confirm buffer ownership and no capture coupling.
   If the only available stage is shared or would reduce sensor FPS, do not
   activate it. Validate identity restore and timing/atomic commit first.
3. Compare an identical camera/lens/scene across stock normal, stock shutter
   preview, and proposed smooth preview: external video of LCD for effective
   refresh and dial-to-brightness latency. Goal: normal stock-mode FPS with no
   additional frame-loop workload; brightness direction within two ordinary
   frame intervals of a fresh setting/meter sample. No promised numerical FPS.
4. Compare JPEG/RAW exposure and Film Hook profiles, AF, half/full press,
   native Preview, mode switches, flash and sleep/wake; test in bright and dark
   scenes. Confirm no stuck gain, capture changes or persistent writes.

Digital gain cannot invent clipped highlights or shadow detail and is only
a brightness approximation, especially with long exposures and film tone
curves. Histogram remains stock unless separately verified for display-only
simulation. The user prioritizes fluid live view over exact optical effects.
