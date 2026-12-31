# dev.6.3 hardware findings — GF1 M Live View (2027-01-01)

Real-device video of the D63 diagnostic confirms the four-line panel in
ordinary record Live View; the footage is not included in this repository.
The following are selected readable frames, not a measured frame-rate test.

| Time (s) | Camera UI | ISO code | Tv Q8 | Av Q8 | meter halfword | meter UI |
|---:|---|---|---|---|---|---|
| 0.00 | M, 1/160, ISO 800, f/2 | 0E | 0756 | 0200 | FFFF | FF |
| 8.34 | M, 1/400, ISO 800, f/2 | 0E | 08AB | 0200 | FFFB | FB |
| 16.67 | M, 1/500, ISO 800, f/2 | 0E | 0900 | 0200 | FFFA | FA |
| ~33.3 | M, 1/500, ISO 200, f/2 | 08 | 0900 | 0200 | FFF7 | F7 |
| 41.62 | M, 1/500, ISO 200, f/2.8 | 08 | 0900 | 0300 | FFF7 | F7 |
| 53.03 | M, 1/500, ISO 200, f/3.5 | 08 | 0900 | 03AA | FFF7 | F7 |

Shutter changes from 0x0756 to 0x08AB to 0x0900 produce exactly the
expected approximately -4 then -1 signed thirds of a stop. UI and
feedback copies match at these times. The physical ISO and aperture
codes also change as predicted. The ISO drop and aperture stop-down
lead to/conserve the negative clamp (-9), so the clip cannot distinguish
continued changes beyond it or fully verify nonsaturated ISO/Av meter
response. Camera angle shifts during the sequence, so this is correlation,
not laboratory photometry. The observed negative polarity corresponds to
underexposure, supporting GF1_METER_POSITIVE_BRIGHTENS for the meter planner.
The positive range, freshness, source luma and full exposure simulation
are not proven. Do not treat two equal copies as a fresh sample.

## Native Preview comparison
At 53.03s, f/3.5, 1/500, ISO 200, native PRE 0, SUB 00, IND 00:
the live image is bright. Around 58.32s the LCD shows the stock
SHTR SPEED EFFECT prompt, PRE 1, SUB 01, IND 02, same exposure settings,
and visibly darker image. At 71.02s with native Preview active,
f/2.2, 1/100, ISO 200, meter FFFB/UI FB.
Through sampled ordinary and preview frames the output route is 01,
the shadow contrast G=0x50 and brightness B=0x10, LCD indices BR/CT=3.
This distinguishes the native Preview effect from the **observed RAM
output shadows**. It does not prove the physical output registers'
ownership, transform ordering, actual brightness, or safe write timing.

## Next targeted calibration — no new binary needed
Use already installed dev.6.3. With still M, fixed scene, no native
Preview, and phone exposure locked if available:
1. Record baseline with stock LCD MODE OFF and MONITOR neutral (or
   note previous indices).
2. Setup > MONITOR: lower the brightness by two native menu steps,
   confirm and exit to Live View. Record D63 LCD BR/CT and OUT G/B,
   image shadows/midtones/highlights and white UI icons. Restore.
3. Repeat separately for contrast/saturation using native left/right
   controls, record and restore. Optionally check the positive direction.
4. If normal white UI elements change with image brightness or contrast
   changes saturation/colour rather than image luminance, the output
   path may be unsuitable as an exposure gain, not an implementation
   success. We need an image-only stage or another approach.

Panasonic operating instructions VQT2G44, p.33, describes the monitor
brightness/contrast/saturation control separately from LCD MODE.
https://help.na.panasonic.com/wp-content/uploads/2023/02/DMCGF1_VQT2G44_ENG.pdf#page=33

No direct writes or native calls from this diagnostic. The host planner
remains fail-closed unless a future adapter proves display-only ownership,
safe commit and restoration, and a fresh input. The optional native
monitor calibration is the next experiment, not a promise to implement
a simple backlight dimmer as exposure simulation.

Both original v1.0.1 menu flicker and first-key miss have been reported on
this same device, and remain independent defects.
