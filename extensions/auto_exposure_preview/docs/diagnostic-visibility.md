# dev.6.3 – hardware-confirmed geometry (2027-01-01)

User's two dev.6.2 photographs: both show state 0x27, record app 1,
W 0169, H 00F0, STR 00000180, GUARD 0. The plane-0 getter alternates
between 1064D000 and 106CB900. Mode 12, ISO 0E, AV 0200 and TV
0700 -> 0900. Meter FFF7 and UI F7 in both shots; signed -9 candidate
is at the static traced clamp. The photos do not establish meter polarity,
freshness, exact displayed brightness or a usable gain backend.

The former width==360 check excluded the actual 361-pixel OSD. New live
panel guard accepts width 360/361, height 240, stride exactly 384, and
only the two traced buffer addresses (including their known aliases).
The menu title reports D63 OFF, and the geometry guard should now pass.
After closing the menu, the existing flip callback may draw a compact
4-line panel in ordinary record app 1/UI state 1, not movie. Buffer and
state are checked again before painting. No additional refresh, key
injection, flash or exposure/display register writes. Measurements are
instantaneous raw values, not an assured synchronized snapshot.

## Real camera test
- With matching v1.0.1 loader, turn camera off and replace only GF1HOOK.BIN.
  Keep GF1LOOKS.BIN; do not flash. Activate via long Q.MENU once per power
  cycle and close normally. If no panel, photograph D63 OFF/GUARD first.
- In M, aim at an evenly lit subject and adjust settings until the stock
  meter approaches 0 (avoid the saturated +/-3 EV ends).
- Film the ordinary Live View with the four-line panel visible and the
  stock exposure bar; change shutter by one stop faster then back, ISO by
  one stop higher then back, and aperture by one stop smaller then back.
  Do not change composition, ISO, shutter or aperture other than the one
  being tested. Pause a second or two at each setting. If possible lock
  the external phone camera exposure. With settings fixed, move to
  brighter and darker subjects. Record whether the overlay vanishes,
  flickers, or slows down relative to original; no log file needed.
- Optionally photograph the panel with native Preview off/on and exit.
  Panel absent on other UI states is expected.
- Stop and restore original runtime with camera off if unexpected behavior.
  No claim of working smooth exposure simulation or hardware safety.

Both menu flicker and first-key miss reproduced on the original v1.0.1
per user report. They are separate from the diagnostic geometry fault.
The stock dispatcher filters key events before its state handlers, and
the original Film Hook throttles events with nonzero high argument bits
before checking MENU/SET. Either may contribute; there is not yet proof.
No change to key handling or upstream menu rendering in this build other
than the existing NO FILM diagnostic title. Avoid patching the global key
filter or buffer flip blindly.

---

# dev.6.2 – menu-only diagnostic (2027-01-01)

Real GF1 photo confirms NO FILM D61 DIAG, but no external diagnostic panel.
The user confirms the original v1.0.1 also flickers. The first-key issue still
needs a baseline test. Do not assume an OSD-address guard was the sole cause.
Do not try to fix key handling or the native buffer flip until isolated.

dev.6.2 restores the upstream osd_on_flip implementation and leaves all other
UI, key, refresh, loader, film recipe and flash code unchanged. Only when
NO FILM (OFF STOCK) is highlighted, the existing menu title area is replaced
with three compact 5x7 lines:
- D62 OFF S / A / FB: raw UI state, actual app getter and raw plane-0 pointer.
- W / H / STR / GUARD: dimensions, stride and whether dev.6.1's framebuffer
  guard would accept the observed geometry/address.
- M / ISO / TV / AV / EV / UI: raw mode, selected-setting and meter candidates.

All fields are hex. These are instantaneous observations while the Film Hook
menu owns the UI, NOT synchronized live-view measurements, calibrated EV,
or measured frame cadence. Title helper uses the original renderer's
framebuffer, verifies text bounds and falls back to NO FILM D62 FALLBACK
if unsafe. No separate panel expected in Live View. No exposure register
writes, new ISR, gain adjustment or automatic Preview.

## Device test
1. Turn camera off; back up original matching GF1HOOK.BIN.
2. With the installed official v1.0.1 loader, replace only GF1HOOK.BIN on SD,
   leaving GF1LOOKS.BIN unchanged. Do not flash any GF1__*.bin.
3. On M, set fixed ISO and aperture, e.g. ISO 800, f/2.0. Set 1/125 sec.
4. Open Film Hook with long Q.MENU, release it, navigate to OFF STOCK (index 0).
   Photograph the three rows or fallback label. Tap MENU/SET once after a
   short wait; report whether it closes immediately.
5. Point the camera at the same scene, change to 1/500 sec, then reopen OFF
   STOCK and photograph again. After close, compare flicker and responsiveness.
6. With the original v1.0.1 runtime restored and a full power cycle, repeat
   the first-key test. If it also ignores the first key, treat that separately
   from the exposure work. If camera becomes unresponsive, stop testing and
   power off before returning to the original SD file.

These checks provide a limited hardware observation, not proof of safe
display gain or a working exposure preview.

---
# dev.6.1 diagnostic visibility fix (2027-01-01)
User reports normal Live View with no diagnostic, but the Film Hook menu opens.
This does not alone prove which SD binary is loaded. There is a concrete static
bug: GF1 v1.22 plane-0 getter at 0x7BC4723F can return 0x1064D000 and
0x106CB900 (instruction sites 0x7BC472A0 and 0x7BC472BD). Upstream's
get_uncached_fb masks and ORs those into 0xB464D000 and 0xB46CB900.
The dev.6 guard instead rejected these raw addresses. dev.6.1 permits only
these two additional low values, retaining size/stride/address bounds checks.
No blanket low-memory aliasing, new hook, flash patch or exposure write.

To discriminate wrong SD binary from display guard: choose NO FILM in the
ordinary Film Hook UI. Its title should now include D61 DIAG (instead of STOCK
COLOR). A 9-line panel should appear above the menu if geometry matches, and
in ordinary Live View after closing the menu. First line D61 S / A / FB reports
UI state, app mode, raw framebuffer pointer and the read status. MATCH means
two matching reads, CHANGING means samples differed (the second sample is for
observation only), READ FAIL means no complete sample. These are not verified
meter freshness or exposure units. No data is used to control exposure.
The strict capture API still rejects unequal samples.

If D61 DIAG is visible but there is no panel, report a clear screen photo
with the menu open and one after closing; no flash needed. Check stock mode
with a power cycle, not while the SD file is being read/written. If uncertain,
replace the original 1.0.1 runtime. Film Hook SD runtime is still experimental.
