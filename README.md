# Lumix DMC-GF1 Film Hook Mod

[![Latest Release](https://img.shields.io/github/v/release/huubinh-git/lumix_gf1_hook_mod?style=flat-square)](https://github.com/huubinh-git/lumix_gf1_hook_mod/releases)

A lightweight, SD-resident **63-roll Film Simulation Hook** for the **Panasonic Lumix DMC-GF1** (Venus Engine HD, MN10300).

> **Download:** Grab the ready-to-use builder ZIP from the **[Releases](https://github.com/huubinh-git/lumix_gf1_hook_mod/releases)** page (or clone this repo).

Only a **755-byte SD-Loader** is written into an unused Flash code cave (`0x404F0000`). The Film Hook UI, 63 calibrated film colour recipes, and live ISP colour hook all run from your SD card (`GF1HOOK.BIN` + `GF1LOOKS.BIN`). Removing the files from your SD card instantly restores 100% stock camera behaviour.

---

## Features

- **63 Film Simulation Recipes** calibrated for the GF1 sensor tone curve, daylight colour matrix, and 12-sector hue table (colour negative, slide, cinema, and monochrome stocks).
- **Live View + JPEG Output**: Live View updates immediately as you browse rolls, and half-shutter / capture commits the selected recipe directly to the GF1 ISP hardware.
- **Zero-Tear Canister Bar UI**: Crisp hardware-palette film canister overlay rendered strictly to the inactive OSD back-buffer.
- **100% Stock Short-Press Q.MENU**: Short-pressing `Q.MENU` opens Panasonic's original Quick Menu as usual; holding `Q.MENU` briefly (~0.3 s) opens the Film Hook overlay.
- **Safe SD-Resident Architecture**: Only **766 bytes** of Flash are patched (plus version header), leaving boot vectors, NOR updater, and factory calibration/EEPROM (`0x407F0000..0x407FFFFF`) completely untouched.
- **One-Command Python Builder**: Pure Python 3 standard library — no compiler, WSL, or external dependencies needed.

---

## Quick Start (One Command)

### Step 0 — Download Stock Panasonic Firmware (`GF1__122.bin`)

Stock Panasonic firmware is copyrighted and is **not** included in this repository or release ZIP. Download it directly from Panasonic's official support site:

1. Open Panasonic's official **[DMC-GF1 Firmware Ver. 1.2 Download Page](https://av.jpn.support.panasonic.com/support/global/cs/dsc/download/fts/dl/gf1.html)** *(or browse the [LUMIX Micro Four Thirds Firmware Hub](https://av.jpn.support.panasonic.com/support/global/cs/dsc/download/fts/index.html) → **DMC-GF1**)*.
2. Scroll down, accept the license agreement, and download the firmware archive (`GF1__122.zip` for macOS/Linux or `GF1__122.exe` for Windows).
3. Extract **`GF1__122.bin`** and place it in the **same folder as `build_firmware.py`** *(you can also pass `GF1__122.zip` directly to `build_firmware.py`)*.
   - Expected SHA-256 of `GF1__122.bin`: `c100997454c731a79c22995376ef893af01c5fd562bfc15527b4bda02681b9b3`
   - Requires **Python 3.8+** (standard library only — no `pip install` needed).

### 1. International GF1 (Default)

```bash
python build_firmware.py GF1__122.bin
```

### 2. Japanese (JDM) GF1 (All Menu Languages)

For Japanese-market GF1 bodies (`DMC-GF1` Japanese bottom plate) that need English / multi-language menus unlocked on both the modded firmware and the stock restore firmware:

```bash
python build_firmware.py GF1__122.bin --jp
```

### 3. Already Running PTool or an Earlier Mod?

If your camera previously flashed a PTool-patched firmware (common on second-hand Japanese bodies unlocked to English) and ignores `GF1__123.bin`, pass a higher `--upd-ver` value — for example `0x1010` (or `0x2000` if still ignored; valid up to `0xFFFE`):

```bash
# International GF1 with higher internal revision:
python build_firmware.py GF1__122.bin --upd-ver 0x1010

# Japanese (JDM) GF1 with higher internal revision:
python build_firmware.py GF1__122.bin --jp --upd-ver 0x1010
```

### Generated Files (`./out/`)

| File | Purpose |
|---|---|
| `GF1__123.bin` | Modded firmware containing the 755-byte Flash SD-Loader |
| `GF1__124.bin` | Stock restore firmware (reverts Flash to 100% stock; preserves `--jp` languages if built with `--jp`) |
| `GF1HOOK.BIN` | SD-resident Film Hook UI & ISP colour runtime |
| `GF1LOOKS.BIN` | 63 calibrated GF1 film simulation recipes |

---

## Installation

1. **Charge your battery to 100%.**
2. Copy **only** `out/GF1__123.bin` to the root directory of a FAT32 SD/SDHC card.
3. Insert the card into the GF1, turn the camera ON, and press **Playback (▶)**.
4. Select **Yes** when prompted to update firmware and wait until the camera restarts cleanly (~30–60 seconds). Do **not** power off during flashing.
5. Delete `GF1__123.bin` from the SD card (keep `out/GF1__124.bin` backed up on your computer in case you ever want to uninstall).
6. Copy `out/GF1HOOK.BIN` and `out/GF1LOOKS.BIN` to the root directory of your SD card.

---

## Controls

| Action | Result |
|---|---|
| Short-press **Q.MENU** | Stock Panasonic Quick Menu (unchanged) |
| Hold **Q.MENU** (~0.3 s) | Open the **Film Hook** overlay |
| **◀ / ▶** (in Hook UI) | Browse Stock + 63 film rolls with instant Live View preview |
| **MENU/SET** or **Half-Shutter** | Commit selected film roll and close overlay (ready to shoot) |
| **DISP.** or **Q.MENU** (in Hook UI) | Close overlay and keep previous selection |

> **Tip:** Select slot **0 (`NO FILM`)** in the overlay to return to Panasonic's unmodified factory colour profile at any time.

---

## Uninstalling / Restoring Stock Firmware

- **Temporary disable:** Simply delete or rename `GF1HOOK.BIN` on your SD card. Without it, the loader immediately falls through to stock Q.MENU.
- **Full Flash restore:** Copy `out/GF1__124.bin` to the root of your SD card, press **Playback (▶)**, and confirm the update to restore 100% stock Panasonic Flash code.

---

## Upgrading & Firmware Version Registry

- **UI / Film Recipe Updates (`GF1HOOK.BIN`, `GF1LOOKS.BIN`):** No re-flashing is needed! Simply replace `GF1HOOK.BIN` and `GF1LOOKS.BIN` on your SD card.
- **Flash SD-Loader Updates (only if a future release modifies `src/loader/`):** Because the GF1 updater only accepts firmware with a strictly higher internal `upd_ver`, future Flash updates will increment `upd_ver` monotonically according to the table below:

| Release | Firmware File | Display BCD | Internal `upd_ver` | Notes |
|---|---|---|---|---|
| Stock Panasonic | `GF1__122.bin` | `1.22` | `0x0030` | Official Panasonic Ver. 1.2 |
| **Mod v1.0.x** (current) | `GF1__123.bin` | `1.23` | `0x0031` | Flash SD-Loader v1 |
| **Restore v1.0.x** | `GF1__124.bin` | `1.24` | `0x0032` | 100% Stock Flash restore |
| *Next Flash Loader (reserved)* | `GF1__125.bin` | `1.25` | `0x0033` | Upgrades cleanly over both `0x0031` and `0x0032` |
| *Next Restore (reserved)* | `GF1__126.bin` | `1.26` | `0x0034` | Stock restore after `0x0033` |

*(If your body already ran a PTool firmware with a higher custom `--upd-ver`, pass `--upd-ver` greater than the value you previously flashed.)*

---

## Building from Source (Developers)

End users do **not** need to compile anything — `build_firmware.py` uses prebuilt open-source MN10300 binaries stored in `data/payload.json` (which contains zero Panasonic firmware bytes).

To rebuild `gf1_sdloader.bin` and `GF1HOOK.BIN` from C/ASM source (`src/`), install the `am33_2.0-linux-gcc` (GCC 7.3.0 MN10300) cross-compiler and run:

```bash
make clean all
python3 tools/build_payload.py \
  --sdloader build/gf1_sdloader.bin \
  --hook     build/GF1HOOK.BIN \
  --looks    path/to/GF1LOOKS.BIN \
  --gf1      path/to/GF1__122.bin \
  --out      data/payload.json
```

---

## Acknowledgements

Special thanks to the **[NOVA](https://github.com/frxncyyy/nova)** project for pioneering the Lumix SD-resident film simulation hook architecture and colour recipe inspiration.

---

## Disclaimer

Flashing modified firmware is performed entirely at your own risk. Always verify you have a fully charged battery and keep a backup of your restore firmware (`GF1__124.bin`). This project is not affiliated with or endorsed by Panasonic Corporation.
