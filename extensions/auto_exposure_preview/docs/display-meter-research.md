# dev.5: exposure meter and display-output research

**Static evidence plus host code; not a functioning automatic preview.**
Examined the exact official GF1 1.22 image (SHA-256 verified by
`tools/inspect_stock.py`). No Panasonic firmware image or extracted
disassembly is distributed. The new verifier checks 33 call / operand /
arithmetic anchors for this evidence.

## New meter candidate

The separate 0x400 image feedback block (32 bytes, source image structure
offset 220, mailbox data 0x74275434, UI destination 0x74132BA8) contains
a signed candidate at offset 12:

- 0x7BC5ED4D calculates a signed exposure-related difference, rounds by
  about 42 Q8 units and multiplies by 3 then divides by 256. Another caller
  at 0x7BC60932 takes the result and converts back using *256/3.
- 0x7BC600BF calls that calculation; 0x7BC600C4 stores its byte at
  0x74275DBE. The related stock clamping function 0x7BC5ED92 limits
  to -9..+9.
- 0x7BC59CD8..0x7BC59CDF sign-extends that byte into 0x74275DF6
  in the non-special branch; 0x7BC4AF0F..0x7BC4AF18 copies it into the
  image-side feedback structure at 0x74276F18. 0x7BC469AD and
  0x7BC46AB5 transport the whole block. 0x40017EB4 reads the matching
  UI field at 0x74132BB4 and copies its low byte to 0x7412E87C.
- The Q8 unit is also supported independently by the shutter-value conversion
  0x7BC5F20B (steps of 1/3 EV) and stock selected Tv tables (e.g. one stop 256).

This is stronger evidence than the first feedback block in dev.4. It is
consistent with a signed thirds-of-stop meter / manual exposure assistance.
Physical meaning, sign, freshness, and the relationship to *normal live-view
source brightness* are not established by static analysis. The stock clamp
applies on the traced normal branch; other modes may have different semantics.
Do not treat equality of the two RAM copies as freshness. The diagnostic
monitors both, in hex. The host-only planner accepts an **explicitly
calibrated** sign, matching sign-extended data in [-9,+9], fresh reference
and all existing safety flags; otherwise it bypasses. It stays disabled on
GF1. Its small 38-case sweep covers both possible signs and every in-range
third-stop, and also rejects disagreement, stale data and unknown calibration.

## New display-output path

Inspection of the stock monitor adjustment menu and its display-driver
consumer shows separate RAM fields for LCD and optional EVF. The LCD
brightness menu index at 0x7400BCC6 and contrast/saturation menu index at
0x7400BCF4 are transient native settings (not gain in EV).

- 0x40107E7A reacts to changes in the native setting. In the LCD branch at
  0x40107ECD..0x40107F20, the brightness menu index is mapped through
  calibration and signed clipping into the driver shadow 0x742BC7EC.
  0x40194A40 reads that shadow and writes a halfword to display-control
  register 0x9C000F18. The stock clamp formula limits the signed quantity
  to 9 bits; its optical effect has not been calibrated.
- 0x40107E1C maps the contrast menu index via calibration, limits the
  LCD result to 56..104, and stores stock calibration state. The
  call at 0x40107F52 -> 0x7BCACF38 writes the result to 0x742BC790,
  then through 0x40194A35 -> 0x40194AA6, whose write at 0x40194ACB
  reaches 0x9C000F10. The same native configuration struct contains
  nine coefficients, consistent with a color/output transform.
- 0x7BCACD0F also rebuilds that struct depending on 0x7412C340;
  it uses separate LCD/EVF calibration, so it can overwrite an
  injected result. Do not force the selected output route.
- Other registers and control flags are written in those native routines.
  In particular brightness and contrast menu operations do not isolate an
  independently documented luma coefficient. Do not repurpose the native
  menu setters, saved calibration area, gamma block, backlight, or write
  CPU/ISP registers from the existing OSD hook.

This is the first concrete candidate output path separate from the native
shutter-effect state machine. Its coefficient scale, overlay ordering,
display-only ownership, update timing, and reliable restore on each mode
transition remain unverified. It might affect OSD, contrast, or playback;
the limited native contrast range could be too narrow to approximate
full exposure changes. **No register write adapter is included**. No gain
control or JPEG/RAW invariance is claimed. The diagnostic reads only
precisely traced RAM fields, not MMIO, and does not change any native setting.

## Camera test before a gain-writing build

1. No flash needed for a preliminary stock experiment: choose M in a fixed,
   evenly lit scene and turn LCD MODE / Power LCD off. Note the meter
   result at baseline, ISO doubled, shutter twice as fast and aperture
   one stop narrower. Separately choose Setup > Monitor. Change brightness
   up/down and contrast up/down, one at a time. Compare midtones,
   highlights, blacks and LCD UI icons; restore original (or neutral)
   values. A short external video with locked phone exposure is useful.
   This helps distinguish actual signal adjustment from backlight.
2. If the camera already runs the compatible Film Hook v1.0.0 SD loader,
   build/download the separate dev.5 diagnostic, use a spare SD card with
   original looks and the reviewed runtime. Follow diagnostic-build.md.
   Record the METER, OUT lines alongside the stock scale through all three
   independent setting changes. Hold settings fixed and move between
   bright and dark subjects. Record native Preview/Display and exit.
   This is runtime validation, not an auto-preview feature test.
3. Only after correlating sign and source validity, identify a safe
   display-task commit point and calibrate its actual image-only range.
   Try a small reversible output-only offset first with stock restore
   on exit and watchdog/unknown-state bypass; measure FPS and compare
   JPEG/RAW and brightness direction. Do not enable automatic output when
   those checks fail. A normal sensor cadence alone is not proof of
   smoothness, or safety for a camera lacking hard-button recovery.

The extension stays isolated from upstream Film Hook. The normal flash
builder and its language and update-version behavior are untouched.
