# Technical notes – DMC-GF1 v1.22
Date: 2026-12-31

## Evidence
1. Original project (MIT), [v1.0.0](https://github.com/huubinh-git/lumix_gf1_hook_mod/tree/v1.0.0).
   [platform header](https://github.com/huubinh-git/lumix_gf1_hook_mod/blob/v1.0.0/src/platform/gf1_v122.h),
   [linker symbols](https://github.com/huubinh-git/lumix_gf1_hook_mod/blob/v1.0.0/src/platform_syms.ld),
   [SD loader](https://github.com/huubinh-git/lumix_gf1_hook_mod/blob/v1.0.0/src/loader/sdloader.c).
   Upstream revision inspected: 81cc3aec8b7c45dd3c308413e34428c865785730.
2. [GF1 reverse engineering archive](https://github.com/ocf-archive/lumix-gf1-firmware-tools):
   decompiled code reviewed, including UI dispatch at 0x4002223e. Decompiled
   results are evidence for exploration, not a substitute for disassembly or hardware tests.
3. [Official Panasonic firmware download](https://av.jpn.support.panasonic.com/support/global/cs/dsc/download/fts/dl/gf1.html).
   The required firmware is `GF1__122.bin` (official marketing version 1.2),
   expected SHA-256 c100997454c731a79c22995376ef893af01c5fd562bfc15527b4bda02681b9b3.
4. [Panasonic GF1 operating instructions, pp.85–87 and 125](https://help.panasonic.ca/PCS/OperatingInstructions/DMCGF1-OI-Eng.pdf#page=87).
   The existing Preview function can show aperture effects; DISPLAY in Preview
   switches to shutter-speed preview. Stock simulation range is 8 s–1/1000 s.

## Confirmed static facts
| Item | Value | Evidence |
|---|---|---|
| UI state variable | 0x741211B8 | upstream + decompiled dispatcher |
| UI handler table pointer formula | 0x741211CC + 8*state | decompiled dispatcher |
| Live View state | 0x01 | upstream |
| Live View handler / flash slot | 0x4003F960 / 0x404D1E74 | upstream symbols/header |
| Inferred RAM Live View handler slot | 0x741211D4 | formula above |
| Q.MENU state | 0x27 | upstream |
| Q.MENU original handler / flash slot | 0x4004BCDF / 0x404D1FA4 | upstream |
| Inferred RAM Q.MENU handler slot | 0x74121304 | formula above |
| Asset runtime start / max file size | 0x7BD96220 / 22,016 bytes | upstream |
| App mode 1 | recording/live view, NOT necessarily manual M | upstream |
| ISP colour override | existing 5-byte RAM code hook | upstream |

The original SD loader is triggered by long Q.MENU or Q.MENU + RIGHT: no
guarantee of runtime availability immediately at boot. A RAM-only extension
can only take effect after that runtime has been loaded. The preferred first
hardware prototype should retain the original Flash loader, be explicitly
activated, and disable itself on an unverified target. Power-on auto-loading
would require a new, separately reviewed permanent hook.

## Open reverse engineering (release blockers)
- Exact stock binary, state table and native Preview key call sites verified (see subsequent verification below). Continue to analyze remaining live-view and ISP task paths.
- Correlate the statically identified M/ISO/Tv/Av candidates below with actual
  camera observations; do not confuse M with application recording mode 1.
- Trace the native Preview and DISPLAY transitions to the underlying ISP
  simulation-enable/disable behavior. Distinguish UI state, physical diaphragm,
  AF, and image pipeline settings. Do NOT synthesize repeated Preview key events
  as a substitute for verified ISP behavior.
- Establish a reversible ownership model for native/manual preview, AF, flash,
  sleep/wake, playback, recording, and capture. Verify safe RAM/ABI and cache
  coherency; keep any additional state within verified reserved space.
- Wire the adapter only once all addresses and original bytes are verified.
  Confirm compiled runtime size and header/checksums. Leave the upstream
  prebuilt payload untouched until the new runtime really exists.
- Cross-compile for MN10300 with upstream's documented AM33 GCC toolchain
  (not installed in the current host). Check ELF placement, ABI, BSS and image size.
- Hardware test using an already-installed upstream SD loader; use power-off
  before removing/replacing runtime files. Backup original GF1HOOK.BIN.
  A crash while running RAM code is still possible; RAM-only is not a safety guarantee.

## Acceptance criteria before installable release
1. M mode: ISO, aperture, shutter changes each affect live brightness, including
   repeated fast adjustments; normal viewing and dial controls remain available.
2. P/A/S/movie, playback and menu stay stock; on return to eligible M, simulation
   resumes. Verify manual Preview, half/full shutter, AF/MF, popup flash,
   power cycle, sleep/wake, long exposures and unsupported shutter ranges.
3. Actual JPEG/RAW exposure metadata and capture behavior remain correct; all
   63 profiles and language settings behave as previously.
4. Missing/corrupt runtime files fall back to stock; known valid restore image
   retained; no writes to bootloader, factory calibration, or updater.
5. Document exactly what was tested on hardware, distinguish a brightness-only
   approximation from stock physical DOF/shutter-effect simulation, and issue an
   experimental release only after verified native code generation.

## Controller contract
The host policy defines eligibility and ownership independently from hardware.
The eventual adapter reports actual context and settings; its callbacks must
enable/update/release only live simulation. It must be stable for the duration
of activation, implement idempotent rollback, and never change exposure choices.
On error, the controller latches fault instead of retrying indefinitely.
At present there is **no verified hardware adapter** and thus no runtime is built.

## Subsequent exact-binary verification (same research session)
An archive in the reverse-engineering repository was obtained for **analysis only**,
unpacked privately, and its original firmware matched the exact stock SHA-256
stated above. All per-record and trailer checksums passed. Deframed image SHA-256:
`1453917740734f5873b01640373fd2929b59c65b06a60c592eee3b88c5e8ec75`.
The utility also verified both state pointers and all 89 table slots. No original
firmware image or decompiled source is included in this repository.
Using a local MN10300 disassembler built from GNU binutils' opcode library
(private research tool, not part of this MIT extension), the following call
relationships were verified:

| Observed path | Verified static addresses |
|---|---|
| Preview physical key mask / handler | 0x80 / 0x40026573 |
| DISPLAY physical key mask / handler | 0x40 / 0x4002644A |
| Preview handler enters native preview | 0x400266C1 -> 0x4001FDDE |
| Preview handler exits native preview | 0x400266D2 -> 0x4001FE66 |
| DISPLAY, while preview active, toggles shutter-effect mode | 0x400264D8 -> 0x4001FE28 |
| Enter/toggle calls preview command handler | 0x4001FE0F and 0x4001FE51 -> 0x40031574 |
| Exit calls preview command stop | 0x4001FE66 -> 0x400315BC |
| Active query | 0x4001FE7E reads bit 0x40 at 0x74132F60 |
| Toggle submode | 0x7412119F, switched 0/1 by 0x4001FE28 |
| UI indicator | 0x7412E942 (0/1/2) |
| Candidate shooting mode field | 0x7412E7F4 (exact M value remains unverified) |

This identifies a strong candidate native control path, not yet a proven
auto-exposure algorithm. The stock Live View state handler ignores raw key
events; physical keys are dispatched separately. Consequently, simply
hooking that handler and simulating keys would be incorrect. Next work:
trace native task message handling, verify M and exposure setting fields,
validate the call ABI and safe UI task context, and integrate read-only probe
before invoking the native functions. The newly added header documents
addresses but deliberately does not invoke them.

## dev.2 – exposure settings and preview messages
Disassembly confirms the rear dial enters the routine at 0x40030E25 via a
call at 0x40026C35. A table at 0x40367764 has mode-dependent routes:

| Candidate | Mode code | Entry | Evidence |
|---|---:|---|---|
| A | 0x10 | 0x40030E9F | adjustment of Av |
| S | 0x11 | 0x40030ECC | adjustment of Tv |
| M | 0x12 | 0x40030EDB | selects Av or Tv by dial state |

The M interpretation is reinforced by the 0x12 check in 0x4001F1FC and
by 0x40017BAB committing both Av/Tv fields for 0x12. These mappings are
strong static candidates pending direct correlation with the physical dial.

| Raw field | Address | Anchor |
|---|---|---|
| Shooting mode byte | 0x7412E7F4 | 0x4001F1FC reads and compares 0x12 |
| Av halfword | 0x7412FAA0 | write at 0x40030A1C following 0x40024ADD |
| Tv halfword | 0x7412FAA2 | write at 0x4003097C following 0x40024C1C |
| ISO candidate byte | 0x7412F992 | menu commit at 0x4004D4AC; 1/3-step handling in 0x40016D3E |
| Movie flag candidate | 0x7412FA5B | initialization at 0x40014F99, tested by 0x40018941 |

The exposure settings are stored as camera-specific codes, not directly as
ISO, seconds or f-number. Do not infer physical values from these integers.
Several sentinel values have special meanings (e.g. Tv 0x4000), which require
verification. ISO semantics and the movie flag remain candidates.

Native Preview commands call message dispatch 0x400C6D71 with IDs 0x1320A
(start/set mode) and 0x1320B (stop), and an additional RAM overlay call at
0x7BC470D2. The start command carries submode 0 or 1. Native active-query
and command-active state are distinct. Processing must be understood before
repeating or bypassing commands; a native command being queued is not proof
that brightness simulation is applied. Reissuing it arbitrarily could disturb
AF, aperture or task state.

The added `gf1_preview_probe` captures a pair of matching read-only snapshots
through a supplied reader. It does not contain raw pointer dereferences or
native function calls. It never enables `ap_backend.verified`. A caller must
establish image identity, lifetime, task context, and safe memory access.

Suggested next hardware research (not included as a runnable payload):
1. Integrate a read-only diagnostic overlay in the existing RAM payload,
   with no new Flash writes, and verify the payload size/ABI before testing.
2. Record the fields for P/A/S/M and movie, change only one exposure setting
   at a time, and verify native Preview and DISPLAY transitions.
3. Trace the downstream message consumers and identify capture/AF/flash guards.
4. Only after verified, implement the adapter and exercise auto/manual
   ownership, including pre-dispatch handling of Preview presses so an auto
   instance cannot swallow manual Preview. Test all acceptance criteria.

The offline verifier checks the exact firmware hash, 89 UI table entries,
6 Preview calls, 3 mode table entries, 7 further call targets, 7 opcode/operand
anchors and the M-mode comparison. Both host C test binaries and 7 Python
unit tests passed. No stock firmware or reverse-engineered function bodies
are included. No real-camera behavior is claimed.

## dev.3 – asynchronous native path and diagnostic integration

The earlier description of 0x400C6D71 as a message dispatcher is refined:
disassembly shows a four-word circular trace record at 0x74001EB6-indexed RAM.
The actual task message is sent by 0x7BC470D2 to mailbox 28 (0x1c), and read by
0x7BC47172 from 0x400B3003. The task's hash table 0x404A00FC routes message
0x1320A to 0x10000003, and 0x1320B to 0x10000004. Both reach
0x400B4829 (0x400B36DC), with enable/disable selector and Preview submode.
This ultimately calls 0x7BC4F294 to store a requested 0/1/2 mode at 0x74278FAC.
The image task calls 0x7BC4F2B5 (from 0x7BC4911D), which compares the request
against 0x74278FA8 and conditionally updates 0x74275B04. Further branch and
image-pipeline behavior needs analysis. These are distinct from UI indicator
0x7412E942. Do not write these values directly, or treat a matching mode as
proof of exact physical brightness.

Added upstream-matched 32-bit UI state and application mode reads (previous
probe sampled only low UI state byte). The diagnostic samples the three
additional ISP state words, labels raw values, and draws only to the existing
Film Hook inactive OSD backbuffer if the verified 360x240 geometry and bounded
address/stride checks pass. It does not schedule any native commands or call
the controller's backend. See diagnostic-build.md for the separate source
preparation and eventual hardware observation plan.

All static anchors passed inspection of the exact-stock hash. Host unit
tests and source-integrated syntax checks passed; the original packer
self-test passed. No target-linked or hardware-tested binary exists yet.
