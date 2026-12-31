# Menu M2 static evidence and validation

## First action ignored
Stock image v1.22, verified SHA-256 c100997454c731a79c22995376ef893af01c5fd562bfc15527b4bda02681b9b3.
Original hook_ui_open calls fw_qmenu_close_restore (0x4003F884),
which clears 0x7412E943, restores state 1 and invokes 0x40022772 at
0x4003F8FC. This calls 0x40028295, which sets the native key lock
byte 0x741214CC to 1. The native key-scan path at 0x40024EDB calls
0x400282AA, which checks that byte (except one native special state),
and if locked can choose the restricted scan path at 0x40024EF1.
0x400282A0 is the existing stock unlock: clear that byte and return.
It is used by native transition handlers. The patch calls it through
the established caller-frame ABI only after the expected own
transition and only for a new lock. This is a concrete mechanism
that can explain the reported first-key loss, not proof that every
miss on hardware has this cause. Other native input guards remain.

Stock key dispatch at 0x400224CD packs a high halfword. Original runtime
throttled every event where it was nonzero. M1 correctly resolved the
opening lock on the user's camera but made release events actionable.
On v1.22, 0x40026E15 dispatches D-pad press with D1=0, 0x40026E58
dispatches held repeat with D1=1, and 0x40026AD7 and 0x40026AE6
dispatch left/right release with D1=2 (from scan structure +12).
The adjacent 0x40026AFF table path dispatches additional releases.
The rear dial path at 0x40026EA5 dispatches D1=0. M2 processes press
and detent immediately, consumes phase 2 and unknown phases, throttles
only D-pad phase 1, and resets the repeat divider on release. Other
repeat phases are consumed. No delay-based suppression of genuine taps.
This matches the double-step symptom, but hardware retest is required.

## Flicker
The original RAM hook at 0x7BCAD9A5 is shared by main OSD rendering
(0x400A1B06 with D0=1) and the alternate display path (0x7BC48796
with D0=1), before native presentation. Stock 0x7BC4736B only
toggles plane 0 bank when its flag is set. Thus not every callback
proves a new offscreen bank; the original clear-then-draw sequence
can momentarily blank the entire overlay if a visible bank is reused.
No assumption is made that the native bank switching itself is broken.
M1 builds final colors in a bounded four-line scratch area, compresses
and caches row runs, then writes only differing pixels/words. If the
cache is too small, the bounded stripe fallback still presents complete
colors instead of erasing the full menu. The existing flip trampoline,
native scheduling and palette stay unchanged. The scratch/cache are
initialized data inside the loader's existing 21,984-byte payload
region, not additional RAM addresses. A reentry guard and state/bank
recheck avoid rendering into a changed bank after cache construction.
The original exit restore is kept; direct band clear is bounded.

M2 changes presentation to decode each row in aligned CPU RAM, reuse
identical rows, and compare/write each complete 32-bit VRAM word once.
M1's byte-run presenter could issue multiple byte writes within the
same word when palette changes crossed a word boundary. M2 avoids
those temporary partial pixel groups and reduces uncached operations.
The odd 361st pixel is still a single byte and stride padding is untouched.
The new regression overwrites only the right part of the existing menu
from x=277 through the last active column, then verifies exact recovery
in both supported widths. Video frames provided by the user show a
stable menu in sampled frames; the specific intermittent residual
right-side flicker has not been localized to a stock drawing routine.
M2 is a conservative optimization, not proof of a complete flicker fix;
no additional framebuffer planes, histogram flags or timing registers
are modified.

## Host verification
- Press/release pairs for left/right, up/down; consecutive dial events,
  repeated and released confirm ignored, first press confirm accepted,
  direction wrap/repeat, cancel, shutter, existing lock preserved,
  unexpected state and failed OSD patch.
- 63 films + OFF, two widths (128 combinations), both real bank
  addresses mapped on host, partial right-side repaint recovery. Exact framebuffer comparison against
  original renderer except the deliberate STOCK M2 title; padding,
  upper area, invalid pointer/geometry/state and close bounds.
- CI synthetic native-style font and original recipe template: worst
  compressed cache 8724/10240 B. Local exact-stock-font and actual
  GF1LOOKS records: worst 6796/10240 B. Stock binary/assets not shipped.
- This does not prove hardware timing, task serialization, lock timing,
  or elimination of native OSD redraw/scanout flicker. Actual camera
  validation required. Keep the prior GF1HOOK.BIN to revert.
