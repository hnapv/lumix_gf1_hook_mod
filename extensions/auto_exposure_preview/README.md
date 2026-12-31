# GF1 Film Hook – Auto Exposure Preview (v1.1.0-dev.3)
**Research preview / source only. This is NOT installable firmware.**

An independent module for a future derivative of
[huubinh-git/lumix_gf1_hook_mod](https://github.com/huubinh-git/lumix_gf1_hook_mod).
The original project's 63 film recipes, Japanese language patch, restoration
builder and flash loader are not changed by this research package.

## Intended behavior
- Auto exposure simulation in still-photo M mode; changes to ISO, Tv, Av update
  Live View without pressing Preview.
- Preserve manual settings, normal dial/key behavior, film looks, and capture exposure.
- Suspend for menus, flash, capture and manually requested Preview; restore stock
  behavior outside M.
- Initially use the existing SD loader, so activating it once per power cycle
  through the original Film Hook shortcut would be required. Full power-on
  activation is a separate, higher-risk firmware task.

## Included
- `src/exposure/ap_controller.{c,h}` – portable policy with fail-closed adapter
  gating, transition handling, updates, and rollback/error reporting.
- `src/exposure/gf1_preview_probe.{c,h}` – read-only snapshot interface,
  tested with a mock memory reader; no camera memory access is enabled by default.
- `src/exposure/gf1_diag_*` – raw-field formatter and fixed-address read whitelist.
- `tools/prepare_diag.py` – prepares a separate diagnostic-only SD runtime build
  from the exact audited v1.0.0 sources; no Flash builder is copied.
- `tools/verify_diag_elf.py` – rejects wrong-machine/oversize/BSS/layout errors.
- [Developer diagnostic build & hardware plan](docs/diagnostic-build.md).
- `tools/inspect_stock.py` – read-only official firmware validation and state
  table inspection. It NEVER produces a flashable image.
- `tests/` – a host C mock adapter and Python firmware-container tests.
- `docs/technical-notes.md` – verified findings, open reverse-engineering work,
  integration boundary, and hardware acceptance criteria.
- `docs/upstream-sync.md` – fork/merge strategy.

## Test on a PC
Requires Python 3, make, and a native C compiler (the camera cross compiler is
not required for host tests).

```sh
make test
```

After obtaining the official GF1 firmware from Panasonic, inspect it locally:

```sh
python3 tools/inspect_stock.py /path/to/GF1__122.bin
```

This verifies the exact base image hash and per-record/trailer checksums and
checks the Live View and Q.MENU handler pointers, physical key dispatch and six stock Preview call sites, and the rear-dial/setting/preview-message
anchors. No firmware image is bundled.

## Status
The portable controller, read-only probe, diagnostic formatter and thirteen
Python tests pass on a host PC. The full exact-stock verifier passes. The
native message path is traced into the image-processing mailbox and requested /
applied state candidates. Source integration into audited upstream v1.0.0
passes host C syntax checks. The AM33 target toolchain is not available in this
research host, so no target binary or in-camera test is claimed.

The diagnostic source build is deliberately separate from the normal Film Hook
build. It does not activate Preview automatically. The actual Auto Preview
adapter still requires verified task context, ownership, exposure behavior and
hardware testing. No flash firmware accompanies this development checkpoint.
