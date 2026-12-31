# dev.6.1 diagnostic SD runtime (developer-only)

This is **not Auto Preview yet**, and no diagnostic binary has been validated
on a real GF1. It displays raw internal values without writing them or calling
native exposure functions. The original Film Hook overlay takes precedence.
The research display uses the upstream post-draw framebuffer hook only in
record/live-view (app mode 1, UI state 1); it does not force refresh or add
persistent patches. A RAM crash is still possible; remove the SD runtime only
with the camera off. Do not flash a new firmware to test the overlay.

## Build from a reviewed upstream checkout

Requires an exact reviewed v1.0.0 or v1.0.1 source tag of huubinh-git/lumix_gf1_hook_mod and its
documented AM33 GCC 7.3.0 toolchain. See upstream README and
[official kernel.org cross-toolchain archive](https://www.kernel.org/pub/tools/crosstool/files/bin/x86_64/7.3.0/).
The current research host lacks that target compiler. Native C syntax checking
is NOT target compilation.

From the extension directory, with a separate upstream v1.0.1 checkout:

```sh
make test
python3 tools/prepare_diag.py --profile v1.0.1 --upstream /path/to/upstream-v1.0.1 --out /path/to/new-diag-dir
cd /path/to/new-diag-dir
make
python3 tools/pack_hook.py --verify build/GF1HOOK.DIAG.BIN
```

For the older v1.0.0 loader, use that exact checkout and `--profile v1.0.0` instead. Do not mix the loader, runtime or recipe versions.

Specify `AM33_ROOT` or `CROSS` for your installed compiler if necessary.
The preparer refuses unreviewed source changes, checks 16 upstream files,
copies only allowed source files into a fresh directory and provides a
diagnostic-only Makefile. It omits the flash loader and firmware builder.
The ELF linker and post-link checker require the correct MN10300 ELF machine,
entry 0x7BD96220, no initialized-by-loader BSS assumption, the official RAM
extent, and objcopy correspondence. The upstream packer then checks the 32B
loader header, payload size, CRC32 and FNV1a. These checks cannot prove safety
on hardware.

## Test plan (only after a reviewed actual cross-build)

Use a camera which ALREADY has the matching upstream Film Hook loader installed.
For dev.6 CI artifacts, this means the official v1.0.1 loader.
Verify the standard v1.0.1 runtime works normally before testing.
Backup the original SD files, turn off the camera and use the separate
diagnostic runtime on a spare SD. Keep `GF1LOOKS.BIN` unchanged. The loader
expects the file name GF1HOOK.BIN; rename a reviewed diagnostic runtime for
that card only. Open Film Hook once using long Q.MENU, then close normally.
Select NO FILM; D61 DIAG should replace STOCK COLOR. The diagnostic panel should appear above the Film Hook menu and in recording Live View. See diagnostic-visibility.md for the visibility fix and status line. In other screens
the panel should not draw. Stock Preview is still manual.

Record photos/video of the status line and eight data lines for P/A/S/M. In M, change each setting
individually and note which hexadecimal field changes; do not interpret raw
values as photographic units. Test stock Preview, DISPLAY and exit separately.
Record requested and applied ISP mode; there can be asynchronous lag.
Do not attempt an experimental flash update. If the camera or display behaves
unexpectedly, turn it off, replace the original SD file and stop testing.
This is a diagnostic-only plan, not a claim that the camera is recoverable
from all possible runtime failures.

| Line | Meaning |
|---|---|
| MODE / SUB / MOV | Candidate shooting mode, submode, movie flag |
| ISO / TV / AV | Raw settings candidates |
| PREVIEW / SUB / UI / CMD | Stock bit, Preview submode, UI indicator, command byte |
| REQ / AP / PIPE | Requested mode, mode transition state, pipeline state (candidates) |
| FB / AM / 8E / 90 | Raw feedback word, M-assistance candidate and two raw halfwords |
| 92 / 94 / 96 / 9A / A4 | Additional UI-feedback halfwords (not EV values) |
| METER / UI / BR / CT | Separate signed meter candidate (raw halfword & UI byte), LCD menu indexes |
| OUT / G / B | Output-route byte and two driver shadow values (not calibrated gain) |

See [smooth preview](smooth-preview.md) for the fixed-scene/changed-light correlation plan.
The output is intended to resolve physical-mode/setting correlation and
the distinction between a requested preview and its applied state. It must not
be used as proof of accurate exposure simulation.

See [dev.5 display and meter evidence](display-meter-research.md) for the revised targeted hardware plan.
