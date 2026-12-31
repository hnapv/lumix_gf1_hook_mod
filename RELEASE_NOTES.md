# Lumix DMC-GF1 Film Hook Mod

A lightweight, SD-resident **63-roll Film Simulation Hook** for the **Panasonic Lumix DMC-GF1** (Venus Engine HD, MN10300).

> **Important:** Stock Panasonic firmware (`GF1__122.bin`) is copyrighted and is **not** included in this release archive. Download the release ZIP, place your own stock `GF1__122.bin` inside the folder, and run one Python command to build your ready-to-flash files.

---

## What's Included in the Release ZIP

- `build_firmware.py` — Pure Python 3 one-command firmware builder (no compiler, WSL, or pip packages required)
- `data/payload.json` — Open-source MN10300 Flash SD-Loader (`755 B`), `GF1HOOK.BIN` runtime, and 63 GF1-calibrated film recipes (zero Panasonic bytes)
- `tools/gf1_frame.py` & `tools/pack_hook.py` — Container framing & dual-checksum verification utilities

---

## Quick Start Guide

### Step 0 — Get Official Stock Firmware (`GF1__122.bin`)
1. Install **Python 3.8+** (no extra packages needed).
2. Download the official **DMC-GF1 Firmware Ver. 1.2** directly from Panasonic:
   - Direct page: **[Panasonic DMC-GF1 Firmware Download](https://av.jpn.support.panasonic.com/support/global/cs/dsc/download/fts/dl/gf1.html)**
   - Firmware index: **[Panasonic LUMIX MFT Support Hub](https://av.jpn.support.panasonic.com/support/global/cs/dsc/download/fts/index.html)** → select **DMC-GF1**
3. Extract **`GF1__122.bin`** (from Panasonic's `.exe` on Windows or `.zip` on macOS/Linux) and copy **`GF1__122.bin`** into the unzipped `lumix_gf1_hook_mod` folder next to `build_firmware.py` *(you can also pass `GF1__122.zip` directly)*.
   - Verified SHA-256: `c100997454c731a79c22995376ef893af01c5fd562bfc15527b4bda02681b9b3`

### Step 1 — Build Firmware & SD Files

Unzip `lumix_gf1_hook_mod-v*.zip`, open a terminal inside the folder, and run **one** command:

- **International GF1 (Default):**
  ```bash
  python build_firmware.py GF1__122.bin
  ```

- **Japanese (JDM) GF1 (All Menu Languages unlocked on both mod & restore):**
  ```bash
  python build_firmware.py GF1__122.bin --jp
  ```

- **Upgrading from PTool or an earlier mod** (if the camera ignores `GF1__123.bin`, raise `--upd-ver`):
  ```bash
  python build_firmware.py GF1__122.bin --jp --upd-ver 0x1008
  ```

This generates 4 verified files inside `./out/`:
| File | Description |
|---|---|
| `GF1__123.bin` | Modded firmware with the 755-byte Flash SD-Loader |
| `GF1__124.bin` | Stock restore firmware (keeps `--jp` languages if built with `--jp`) |
| `GF1HOOK.BIN` | SD-resident 35mm Film Hook UI + ISP colour hook runtime |
| `GF1LOOKS.BIN` | 63 film simulation recipes calibrated to GF1's Venus Engine HD ISP |

### Step 2 — Flash Firmware Once
1. Charge your battery to **100%**.
2. Copy **only** `out/GF1__123.bin` to the root of a FAT32 SD/SDHC card.
3. Insert the card into your GF1, power ON, press **Playback (▶)**, and select **Yes**.
4. Wait ~30–60 s until the camera restarts cleanly. Do **not** power off during flashing.
5. Delete `GF1__123.bin` from the SD card (keep `out/GF1__124.bin` backed up on your PC).

### Step 3 — Copy SD Runtime Files
Copy `out/GF1HOOK.BIN` and `out/GF1LOOKS.BIN` to the root directory of your SD card.

---

## Controls

| Action | Result |
|---|---|
| Short-press **Q.MENU** | Original Panasonic Quick Menu (unchanged) |
| Hold **Q.MENU** (~1.0 s) *(or Hold **Q.MENU** + tap **▶**)* | Open the **Film Hook** overlay |
| **◀ / ▶** or Rear Dial | Browse `NO FILM (STOCK)` + 63 film rolls with Live View preview |
| **▲ / ▼** | Jump ±5 rolls |
| **MENU/SET** or **Half-Shutter** | Commit selected film roll and close overlay (ready to shoot) |
| **DISP.** or **Q.MENU** | Close overlay and restore previous selection |

---

## Uninstall / Restore Stock Firmware

- **Instant disable:** Delete `GF1HOOK.BIN` from your SD card (camera behaves 100% stock).
- **Full Flash restore:** Copy `out/GF1__124.bin` to the root of your SD card and flash via **Playback (▶)**.

---

## Acknowledgements

Special thanks to the **[NOVA](https://github.com/frxncyyy/nova)** project for pioneering the Lumix SD-resident film simulation hook architecture and colour recipe inspiration.
