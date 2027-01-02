# Menu M3 static evidence and validation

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
  original renderer except the deliberate STOCK M3D/F title; padding,
  upper area, invalid pointer/geometry/state and close bounds.
- CI synthetic native-style font and original recipe template: worst
  compressed cache 8724/10240 B. Local exact-stock-font and actual
  GF1LOOKS records: worst 6796/10240 B. Stock binary/assets not shipped.
- This does not prove hardware timing, task serialization, lock timing,
  or elimination of native OSD redraw/scanout flicker. Actual camera
  validation required. Keep the prior GF1HOOK.BIN to revert.

## M3 native bank rotation (experimental)

User hardware confirms M2 fixed double-steps. The 5.74 s M2 video shows
05 -> 06 -> 07; around 1.741 s the header appears partially changed while
the counter and canisters remain on the old selection. Phone rolling
shutter may contribute, so this is evidence of a transition, not direct
proof of the hardware scanout mechanism or of the idle right-side flicker.

The native display code makes the M2 assumption "bank 0 getter = hidden"
unsafe. The main render 0x400A1A13 calls 0x7BC473B7 before drawing,
which calls 0x7BC4736B only when 0x7412AE4A != 1. The latter toggles
0x7412AE44 only if plane-0 flag 0x7412AE46 == 1, then resets that flag.
The new pre-rotate RAM patch checks original six-byte signature
FC A8 46 AE 12 74; preserves caller frame/MDR, executes the original
load at the relocated entry, and resumes at 0x7BC47371. Existing
postdraw patch at 0x7BCAD9A5 is unchanged in ABI. Both signatures are
verified together and the two patches are reverted if read-back fails.

Native 0x7BC47CE2 only submits plane-0 if 0x7412AE46 == 1, using
buffer getter 0x7BC4723F and descriptor type 2. 0x401928C8 sets type 2
and address, passing to 0x40193123 case 2, which writes the address high
and low halfwords into RAM at 0x7412A08C and 0x7412A090 (index 0)
and sets 0x7412A8B0=1. Native 0x40193E86..0x40193EC4 copies those
shadow fields to the display register banks and clears the pending flag.
M3 reads only this stock RAM shadow, never the hardware registers.
It assumes the native pending-clear denotes a completed commit; whether
the display controller has also latched the new address for actual
scanout is not yet verified on hardware. No timing or IRQ changes.

For active menu + known 360/361 x 240 stride 384 + native normal
mode (single/alternate/next-alternate/mode fields zero), exact current
and opposite bank addresses, and valid completed address, M3 makes
native rotation select the opposite bank. If a normal rotate is already
pending, no extra copy; if stock would otherwise reuse the front,
copy 384*240 bytes (all native OSD rows and padding, only to the known
hidden bank) before asking the original routine to toggle. Plane 1
is untouched. Postdraw verifies the selected bank and pending state
before composing and publishing; never writes a known unsafe target
in the checked path. The original stock submit routine is used, with
plane-0 flag set only when a complete menu was rendered. Unknown
modes/unknown address fall back to M2 behavior; pending/unsafe checked
states skip the overlay and request a native refresh. This conservative
fallback does not guarantee elimination of all flicker. Native code
might still redraw a visible bank in unverified/busy paths. A forced
copy costs additional bandwidth; LCD latency/FPS must be measured
on the camera. No body flash update, menu input unchanged from M2.

Tests: exact upstream reference on 128 combinations, right-side partial
repaint, both banks, native shadow states, forced copy, normal rotate,
pending guard, already-hidden path, inactive behavior and exact patch
signature checks. Unit models do not reproduce real LCD scan timing.
The NO FILM marker M3D reports the checked path; M3F fallback.

## M4-DIAG: measured fallback, gather native display state

The Japanese GF1 reported STOCK M3F with continued flicker and no input
lag. This proves the guarded M3 path was not used for the rendered
header; it does not uniquely identify the failed condition. M4 returns
to the verified M2 presenter and retains the two exact-signature RAM
hooks. It does not force rotation or write native display bank flags.
The M4 snapshot is a diagnostic, not a proposed final display fix.

The pre-rotation entry is read-only; the postdraw leaf
0x7BCAD9A5 executes its original store on both phases (D0=1 and D0=0).
After the D0=0 store, a helper preserving D0/D1/A0/A1/MDR samples
the native state and freezes the three rows. A stock refresh request
writes the stock asynchronous redraw flag, not display registers.
The native show path remains unmodified. Each row's nine hex bytes
are from 0x7412AE00 offsets 44,45,46,47,4A,54,55,56,57.
S is plane-0 driver address shadow (high/low halfwords at 0x7412A08C/90),
F is the existing native bank getter result, Q is plane-1 driver address
shadow (0x7412A08E/92), P is the OR of pending flag values before/after
sampling (0x7412A8B0). R captures the original rotate entry; B is sampled
at the existing D0=1 postdraw callback; A is sampled at D0=0. Snapshots
are not guaranteed atomic against the display interrupt. If the rotate
entry never appears over four B/A pairs, show R NONE. Samples are frozen
until OFF is deselected or the menu closes. No firmware or asset bytes
are shipped in the diagnostic package.

One plausible explanation is the alternate-bank path: stock
0x400A1A65 sets both 0x7412AE55 and 0x7412AE54, then clears AE54 before
normal drawing, and 0x7BC478C1 sets AE54 from AE55 before submitting.
M3's strict no-alternate gate can reject this state. Verify actual
flags, shadows and getter before allowing any additional path.
Host tests confirm M2 menu input, exact non-header pixels for all 128
selection/width cases (both banks), read-only native RAM, frozen R/B/A,
restart and R NONE. These tests cannot establish real-camera scanout
timing or guarantee elimination of flicker.

## M5: accept camera-measured native mode 1

The user's photo of M4 on Japanese GF1 (2027-01-01) shows:

- R: bank 0, plane-0 flip 1, no single/alternate/next-alternate,
  AE56 = 1 (mode 1), S/F 1064D000, pending 0.
- B: bank 1, plane-0 flip 1, same mode, S 1064D000, F 106CB900,
  pending 0.
- A: S 106CB900, Q 106CB900, pending 1.

Thus the strict AE56==0 gate in M3 excludes the actual native mode
documented by M4. The native 7BC478C1 dispatches mode 1 to 7BC47C16
rather than 7BC47B1F, but both converge on 7BC47CE2, with the same
bank getter (7BC4723F) and type-2 descriptor. M5 accepts mode 0 or 1,
with the existing conservative checks, rejecting mode 2.

Correction to M4 field terminology: S and Q are the two **output
channels' shadows for the same plane 0**, not plane 0 and plane 1.
40193123 case 2 uses descriptor index *2 for address high halfwords
7412A08C/8E and low halfwords 7412A090/92. 40193E86 copies those
into both output register groups when pending flag A8B0 is set.
Descriptor case 3 instead uses 7412A194/198 and pending A8B4 (plane 1).
M5 requires S and Q to agree on a stable exact native bank address
and pending==0 before inferring a hidden buffer; disagreeing/unknown
addresses do not trigger a forced rotation. The photo shows equality
at A; whether both agree at every future R/B remains hardware-dependent.

The stock main draw calls 7BC473B7/7BC4736B before drawing and D0=1
postdraw 7BCAD9A5 before 7BC478C1. Another caller, 7BC4878E, changes
AE58 (display offset) then calls the same publish hook without rotating
or drawing pixels. For a no-rotate checked visible-bank callback, do
not repaint and do not request a full redraw if the menu cache already
matches the selection/geometry. Input changes already trigger refresh.
A main-frame pending or unsafe case still requests a native refresh.
Only use M2 fallback when native policy is unrecognized. This retains
the stable input and doesn't alter native ISP/preview behavior.

The measured M4 capture proves one native rotation/submit and its mode,
not that all residual flicker is due to rotation. A separate plane-1
overlay, histogram or unrelated native refresh could still overlap
the menu. M5D means the checked path was used for the visible marker;
M5F means fallback. Host tests exercise mode 1, matched/mismatched
output channels, unsupported mode, pending, no-rotate callback,
native and forced rotations, exact original pixels, and patch guards.
No real-camera latency guarantee or full flicker-fix claim.

## M6: real-camera histogram isolation; no bank policy

User's 8540.mp4 shows M5F at 0.324 s, film 01 at 0.633 s,
M5D on OFF at 1.633 s, M5F on OFF at 1.967 s. User confirms input
remains smooth but the original right-side flicker persists. Crucially,
with Histogram disabled in the Custom menu, **the flicker disappears**.
This A/B result points to native histogram redraw conflict instead of
a general bank-selection or input problem. Do not force bank modes.
Return to the M2 efficient renderer and input handling.

### Native display-only hook evidence (GF1 1.22)
4007838A..40078895 is the 64-bin native Histogram renderer: reads
64 u8 bins (4007863C..40078657), calculates position and bounds
(4007842C..40078478), and renders border/background and per-column
bars (40078708..40078893). The user-visible yellow graph occupies
the same right/lower area as Film Hook. It draws using:
- rectangle primitive 7BC47D51 (six bytes F8 93 18 F8 B8 34;
  resume 7BC47D57, native RET [D2,D3,A2,A3],44)
- histogram frame primitive 7BC47F08 (six bytes F8 93 0C F8 B8 28;
  resume 7BC47F0E, native RET [D2,D3,A2,A3],32)
- bitmap/icon primitive 7BC4840B (eight bytes F1 D2 F8 9B 1E F8 97 1C;
  resume 7BC48413, native RET [D2,D3,A2,A3],52)

Direct call sites from 4007838A are respectively
400786CF, 40078782, 4007879C, 400787B0, 400787CB, 40078865, 4007887B;
400786A4, 40078708, 40078722, 40078737, 40078750, 4007882A, 40078841;
4007852C, 4007857B, 400785D4, 40078621.
Each has an in-range return PC and the same CALL register mask and
frame size as the native epilogue. No other direct call to 7BC47F08
was found in the audited binary. Other rectangle/icon callers must pass.

Panasonic MN1030/MN103S Series Instruction Manual, sections on CALL,
RET/RETF and usage 3.9, confirms CALL places the return PC in MDR.
The guard first saves D0 and uses two instructions before reading MDR.
MDR is never changed; RETF restores the original frame (44,32,52).
Guard requires return PC >= 4007838A and < 40078896, hook_open==1
at 7BD9200C, UI state 27h and app mode 1. When allowed, D0 and SP are
restored and the original complete first instructions replayed,
then resume native code. When blocked, only a private initialized
module byte is set and original return frame restored; native
Histogram setting and metering values untouched. Probe doesn't
suppress unrelated histogram code paths (e.g. playback RGB histogram).

Install fails closed unless all four exact native signatures match.
No body flash modifications, no native bank flags or extra copies.
Input and OSD pixels tested against M2/stock reference in 128 cases;
verify all four patch widths, marker latching and reset. Unit tests
do not execute physical AM33 behavior, so inspect cross-compiled
assembly and test on camera. On exit the normal M2 UI restore
requests native redraw; the guard automatically stops blocking.
Actual return of Histogram and absence of flicker need confirmation.

## M7 colour start diagnostic (hardware report)
M6H passed on user's camera. Film Hook initially does not change colour in
both A and M; pressing half-shutter makes monochrome effective, and subsequent
film selections change immediately. Mode change can also activate it.
This suggests delayed binding or update of the native processing record, not
an absent UI event or a filter restricted to a shooting mode.

Native trace: 0x7BC86081 calls 0x7BC860CC then 0x7BC860F4 with
A0=0x74276E30 (context), A1=0x74276BC8 (global colour record).
0x7BC860F4 calls 0x7BC87256 at the upstream hook site 0x7BC86289.
The global record's tone pointer is +8 (0x74276BD0). Another path,
0x7BC4AB07, calls 0x7BC860F4 at 0x7BC4AB7B with a stack-local record.
0x7BC48EE8 calls the global record builder only when 0x74275AC8 is nonzero.
0x400B0DC8 calls 0x7BC48EE8 after a native command/flag check. These are
not verified safe to invoke from the Film Hook UI context.

M7 records when the existing substitution runs with A2 equal to the global
record vs another record, and samples whether the global tone pointer now
references the active look. No new native patch target, native calls, settings
writes or force-refresh. D0 is scratch at the original call, A0 and A1
preserved. The marker is latched and the RLE cache rebuilt only on state
changes. Native pointer binding alone is not proof of hardware upload.

## M8 recording configuration dirty request (candidate, not hardware verified)

Hardware M7 before/after: P1A1L0C0T0H1 -> P1A1L1C0T1H1, image red/colour
-> monochrome. Changing native Film Mode via Q.MENU also activates the
monochrome without shutter or mode dial, confirmed by tester.

Native Q.MENU setting dispatch table at 0x4036C31C maps setting ID 1 to
0x4004D4F8. That branch updates stock Film Mode selection, calls 0x400170C9
and 0x40015E0B, then common tail 0x4004D82C calls 0x4001D5E9. Another
stock Film Mode path at 0x4004A3B7..0x4004A3EC calls the same notification.
0x4001D5E9 is exactly [80 01 FC 82 9C 2D 13 74 DE 00 00]:
mov 1,d0; movbu d0,(0x74132D9C); retf [],0.
The stock UI worker 0x40012ACD receives normal messages and calls
0x40012B90 (dispatch) then 0x4001D53A at 0x40012B51. The latter tests
flags 0x74132D9C/D/E, copies current settings via 0x7BC46B41 using native
lock/unlock, and clears those flags. 0x7BC46B41 marks pending configuration
data in 0x74275618; 0x7BC468BB consumes that data via 0x400B1013 during
the ISP command path. The worker may defer actual colour rebuild until
a native command, so this is not a proven colour-refresh primitive.

M8 calls only the verified UI-level dirty marker in normal Rec UI
event context. No native Film Mode values are changed, no direct call to
0x4001D53A/0x7BC860F4/0x400B0DC8, no direct native record writes. Only
when expected binding differs from current tone pointer; at most one
request per desired binding pending in menu and one on explicit close.
M6 and M7 instrumentation are retained; R reports request invocation.
The existing native binding and hardware pipeline remain authoritative.
Host tests simulate mark calls, signature mismatch, matching state,
scrolling, explicit retry, shutter exclusion and non-Rec exclusion, plus
M6/M7 pixel/guard regression. They do not prove hardware behavior.
