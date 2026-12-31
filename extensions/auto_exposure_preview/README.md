# GF1 Film Hook – Auto Exposure Preview (v1.1.0-dev.6.3)
**Research diagnostic SD runtime. This is NOT flashable firmware or an Auto Preview release.**

An independent module for a future derivative of
[huubinh-git/lumix_gf1_hook_mod](https://github.com/huubinh-git/lumix_gf1_hook_mod).
The original project's 63 film recipes, Japanese language patch, restoration
builder and flash loader are not changed by this research package.

## Smooth Live View direction
**Priority: preserve normal Live View frame cadence.** The new exposure core calculates a display-only gain from selected versus actual live exposure, without enabling native shutter-speed effect. dev.5 traces the native LCD/EVF control path to hardware display registers and identifies a signed thirds-of-stop meter candidate. No safe display-only GF1 backend has been validated on hardware. See [dev.5 research](docs/display-meter-research.md). See [smooth preview design and feedback research](docs/smooth-preview.md).

## dev.6.3: validated framebuffer geometry
The user's dev.6.2 photos show width 0x0169 (361), height 0x00F0 (240),
stride 0x180 (384), and both plane-0 pointers 0x1064D000 and 0x106CB900.
The earlier strict 360-pixel check blocked the panel. dev.6.3 supports
360/361 and uses only the observed buffer addresses and stride for new
Live View painting. The small four-line read-only panel is limited to
normal record UI state 1 and is exclusive with the unchanged Film Hook
menu. No new gain control, timers, refresh or key behavior. Both first-key
and flicker issues also occur on upstream v1.0.1 per user report.
See [visibility and hardware test](docs/diagnostic-visibility.md).

**Real-camera video (D63):** the live diagnostic is visible; the raw meter
tracks shutter changes with the expected signed thirds-of-stop polarity,
while ISO and Av raw settings track independently. Native Preview toggles
its state and image brightness without changing the observed LCD output
shadows. The gain backend remains unverified. See
[hardware findings and Monitor calibration](docs/hardware-video-dev63.md).
Follow-up real-device video confirms LCD monitor indices BR 3→1 / CT 3→5
and corresponding output shadows B 0x10→0x00 / G 0x50→0x60. This
validates the mapping at those endpoints, not image-only ownership,
EV scaling or safe commit timing. No new camera binary is released.

## dev.6.2: prior menu-only diagnostic and isolation
Hardware photo confirms D61 DIAG loaded, but the separate panel did not appear.
User reports the original v1.0.1 menu also flickers. The first key may be ignored;
whether that also occurs in stock v1.0.1 is not yet established. This build
restores the exact upstream on-flip body and key/UI code. On NO FILM only,
the already-working title area displays three compact raw status lines:
state/app/framebuffer, dimensions/stride/dev.6.1 address guard, mode/ISO/Tv/Av/meter.
No new painting outside the original menu, no additional refresh, no automatic
preview or gain control. For test steps see [visibility](docs/diagnostic-visibility.md).

## dev.6.1: previous diagnostic visibility attempt
First hardware report: Film Hook menu opens but the dev.6 diagnostic is not
visible. Static review identified a concrete rejected valid framebuffer return:
the stock plane-0 getter can return 0x1064d000 or 0x106cb900, mapped by upstream
to the uncached addresses. dev.6 rejected both. dev.6.1 accepts those exact
known constants, preserves bounds checks, adds a D61 DIAG label under NO FILM
and displays observations with MATCH/CHANGING/READ FAIL status. See
[visibility investigation](docs/diagnostic-visibility.md). This fix still
requires on-device verification. No auto-preview writes are enabled.

## Upstream v1.0.1 support

dev.6 merges the original v1.0.1 release into the development branch, preserving
its updated recipes, shorter Q.MENU hold and Film Studio. The diagnostic does not modify the flash builder or the film recipe file. See [compatibility audit](docs/upstream-v101.md).

## Intended behavior
- Auto exposure simulation in still-photo M mode; changes to ISO, Tv, Av update
  Live View without pressing Preview.
- Preserve manual settings, normal dial/key behavior, film looks, and capture exposure.
- Suspend for menus, flash, capture and manually requested Preview; restore stock
  behavior outside M.
- Initially use the existing SD loader, so activating it once per power cycle
  through the original Film Hook shortcut would be required. Full power-on
  activation is a separate, higher-risk firmware task.

## Included
- `src/smooth/smooth_exposure.{c,h}` – independent fixed-point display-gain planning and reference LUT, not linked into the camera diagnostic.
- `src/exposure/ap_controller.{c,h}` – portable policy with fail-closed adapter
  gating, transition handling, updates, and rollback/error reporting.
- `src/exposure/gf1_preview_probe.{c,h}` – read-only snapshot interface,
  tested with a mock memory reader; no camera memory access is enabled by default.
- `src/exposure/gf1_diag_*` – raw-field formatter and fixed-address read whitelist.
- `tools/prepare_diag.py` – prepares a separate diagnostic-only SD runtime build
  from the exact audited v1.0.0 or v1.0.1 sources; no Flash builder is copied.
- `tools/verify_diag_elf.py` – rejects wrong-machine/oversize/BSS/layout errors.
- [Developer diagnostic build & hardware plan](docs/diagnostic-build.md).
- `tools/inspect_stock.py` – read-only official firmware validation and state
  table inspection. It NEVER produces a flashable image.
- `tests/` – a host C mock adapter and Python firmware-container tests.
- `docs/technical-notes.md` – verified findings, open reverse-engineering work,
  integration boundary, and hardware acceptance criteria.
- `docs/upstream-sync.md` – fork/merge strategy.

## Test on a PC
Requires Python 3, make, and a native C compiler (the camera cross compiler is
not required for host tests).

```sh
make test
```

After obtaining the official GF1 firmware from Panasonic, inspect it locally:

```sh
python3 tools/inspect_stock.py /path/to/GF1__122.bin
```

This verifies the exact base image hash and per-record/trailer checksums and
checks the Live View and Q.MENU handler pointers, physical key dispatch and six stock Preview call sites, and the rear-dial/setting/preview-message
anchors. No firmware image is bundled.

## Status
The portable controller, read-only probe, diagnostic formatter and sixteen
Python tests pass on a host PC. The full exact-stock verifier passes, including 33 new display / meter anchors. dev.6.3 displays a compact read-only Live View panel and retains the menu geometry diagnostic. The host-only calibrated-meter planner passes all 38 in-range third-stop/polarity combinations. The smooth core passes 2,049 EV cases on PC. The
native message path is traced into the image-processing mailbox and requested /
applied state candidates. Source integration into audited upstream v1.0.0
passes host C syntax checks. The local research host has no AM33 compiler. GitHub Actions now builds the
separate diagnostic-only payload using AM33 GCC 7.3.0; **no in-camera test
is claimed**.

[Successful dev.5 CI for the v1.0.0 loader](https://github.com/hnapv/lumix_gf1_hook_mod/actions/runs/52930864039); dev.6 targets v1.0.1 instead.

[Successful dev.4 CI, 2026-12-31](https://github.com/hnapv/lumix_gf1_hook_mod/actions/runs/52909217004): host tests, standalone smooth-core target compilation (MN10300), and cross-build of the six-line read-only SD diagnostic all passed. [Diagnostic artifact](https://github.com/hnapv/lumix_gf1_hook_mod/actions/runs/52909217004/artifacts/18306378992) expires 2027-01-07. **Not the smooth-preview feature**: no display-gain adapter is linked or enabled. No hardware testing.

[Previous dev.3 diagnostic build, 2026-12-31](https://github.com/hnapv/lumix_gf1_hook_mod/actions/runs/52903145840)
verified 7,306 bytes (7,274 payload bytes), entry 0x7BD96220, CRC-32 EF132E28,
FNV-1a 3C86AC80 and SHA-256
`c0b4c9f650a0eabd4221de807c25d217a28c81f766ac9b741993edc1227f3256`.
The CI artifact is for diagnostic developer review only, not a flash image or
an automatic-preview release. It is retained for seven days.

The dev.6 build targets the v1.0.1 loader and remains diagnostic-only; the meter planner has no camera backend and is not linked into the runtime. Prior diagnostic builds read display-driver RAM shadows rather than touching MMIO. dev.6.2 reads only a small subset from the UI and meter feedback.

The diagnostic source build is deliberately separate from the normal Film Hook
build. It does not activate Preview automatically. The actual Auto Preview
adapter still requires verified task context, ownership, exposure behavior and
hardware testing. No flash firmware accompanies this development checkpoint.
