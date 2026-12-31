# Menu M1 static evidence and validation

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
throttled every event where it was nonzero, including non-navigation
actions. M1 throttles only directional repeat code 1; ordinary first
confirm, cancel, dial detent and shutter are processed directly.
Repeated Q.MENU is ignored to avoid closing on the starting hold.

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

## Host verification
- First confirm with high-halfword 0/1/2, first rear-dial detent,
  directional wrap/repeat, Q.MENU hold, cancel, shutter, existing
  lock preserved, unexpected state and failed OSD patch.
- 63 films + OFF, two widths (128 combinations), both real bank
  addresses mapped on host. Exact framebuffer comparison against
  original renderer except the deliberate STOCK M1 title; padding,
  upper area, invalid pointer/geometry/state and close bounds.
- CI synthetic native-style font and original recipe template: worst
  compressed cache 8724/10240 B. Local exact-stock-font and actual
  GF1LOOKS records: worst 6796/10240 B. Stock binary/assets not shipped.
- This does not prove hardware timing, task serialization, lock timing,
  or elimination of native OSD redraw/scanout flicker. Actual camera
  validation required. Keep the prior GF1HOOK.BIN to revert.
