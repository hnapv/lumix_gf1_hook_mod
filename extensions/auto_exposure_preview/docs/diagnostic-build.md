# dev.6.2 diagnostic SD runtime (developer-only)

This is **not Auto Preview yet**. The previous D61 marker was visible on the
user's hardware but its separate panel was not. dev.6.2 shows only three
compact status lines in the existing NO FILM title. No extra Live View
drawing or exposure writes. A RAM crash is still possible; remove the SD
runtime only with the camera off. Never flash a new firmware for this test.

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

For dev.6.2 CI artifacts use a GF1 with the matching Film Hook v1.0.1 loader.
See [menu diagnostics and hardware test](diagnostic-visibility.md).
No changes to firmware version, languages, recipe data or key handling.
The menu diagnostic deliberately does not claim synchronized exposure
feedback, working automatic Preview, or a fix to original menu flicker.

See [smooth preview](smooth-preview.md) for the fixed-scene/changed-light correlation plan
and [dev.5 display and meter evidence](display-meter-research.md).
