# Compatibility checkpoint: upstream v1.0.1 (dev.6)

Reviewed upstream release: https://github.com/huubinh-git/lumix_gf1_hook_mod/releases/tag/v1.0.1
Pinned commit: d5cb1fc2fce56d1b40d2bbe06a6996250913a9ce

All 16 diagnostic build inputs were compared against v1.0.0 after normalising
line endings. Fourteen are identical. The only changed inputs are:
- src/hook/hook_ui.c: comment changes only.
- src/loader/sdloader.h: revised Q.MENU hold constants and related comments.

The runtime imports the same ABI, RAM layout, linker, colour routines and
packer. The upstream payload.json (including new looks) and loader sources
remain exactly upstream; the extension's diagnostic build is isolated and
does not make a flash image. The recipe file must match the v1.0.1 loader.
Generate the standard v1.0.1 SD files with the upstream builder and keep the
v1.0.1 GF1LOOKS.BIN unchanged during subsequent diagnostic testing.

Use --profile v1.0.1 to select the exact verified inputs. v1.0.0 remains
supported as a separate profile. Mixed or unknown source versions fail closed.
The raw eight-line diagnostic and display-only gain planning remain unchanged
from dev.5; no gain or shutter-preview writes are enabled. Cross-build and
host tests do not establish in-camera compatibility. See diagnostic-build.md
for the hardware correlation plan.

For a camera without Film Hook, the diagnostic cannot run on stock firmware.
Installing any flash mod is a separate decision; GF1 has no known hard-button
recovery procedure. Use the upstream guide and review the risk. Do not flash
any generated diagnostic artifact. A model showing BODY Ver. 0.0 does not
establish the internal update counter or the camera's region.
