#!/usr/bin/env python3
r"""
build_firmware.py - One-command firmware builder for Lumix DMC-GF1 Film Hook Mod.

Builds ready-to-flash firmware and SD-card runtime files from your own stock GF1__122.bin
using only Python 3 standard library (no compiler or external dependencies required).

Quick Start:
  International GF1 (default):
    python build_firmware.py GF1__122.bin

  Japanese (JDM) GF1 (unlocks all menu languages on both mod & restore firmware):
    python build_firmware.py GF1__122.bin --jp

  Camera already running PTool or a previous mod (higher internal revision):
    python build_firmware.py GF1__122.bin --jp --upd-ver 0x1004

Outputs (default: ./out/):
  GF1__123.bin   - Modded firmware with tiny Flash SD-Loader (755 bytes in free code cave)
  GF1__124.bin   - Stock restore firmware (100% stock Flash; includes --jp languages if enabled)
  GF1HOOK.BIN    - SD-resident Film Hook UI + ISP colour hook runtime (copy to SD root)
  GF1LOOKS.BIN   - 63 calibrated film recipes (copy to SD root)
"""
import argparse
import base64
import hashlib
import json
import os
import struct
import sys
import zipfile
import zlib

ROOT_DIR = os.path.dirname(os.path.abspath(__file__))
TOOLS_DIR = os.path.join(ROOT_DIR, "tools")
if TOOLS_DIR not in sys.path:
    sys.path.insert(0, TOOLS_DIR)

from gf1_frame import (
    DATA,
    IMAGE_SIZE,
    REC,
    STOCK_SHA256,
    VER_HDR_OFF,
    VER_UPD_OFF1,
    VER_UPD_OFF2,
    VMA,
    compute_trailer,
    frame,
    parse,
    parse_version_bcd,
)
from pack_hook import fnv1a32, verify_bytes as verify_hook

# Exact GF1 v1.22 Flash patch locations
CAVE_OFF = 0x004F0000                       # 0x404F0000 (128 KB all-0xFF free code cave)
CAVE_SIZE = 0x00020000
HOOK_PTR_OFF = 0x004D1FA4                   # 0x404D1FA4 (.data state 0x27 Q.MENU handler)
HOOK_PTR_STOCK = struct.pack("<I", 0x4004BCDF)
HOOK_PTR_NEW = struct.pack("<I", 0x404F0000)

QOPEN_OFF = 0x0004BC20                      # 0x4004BC20 (qmenu_open: call 0x40020AF9,[],0)
QOPEN_STOCK = bytes.fromhex("dd d9 4e fd ff 00 00")
QOPEN_NEW = bytes.fromhex("dd 20 44 4a 00 00 00")  # call 0x404F0040,[],0

# Optional Japanese (JDM) All-Languages unlock (5 bytes total, applied ONLY with --jp)
JP_LANG_PATCHES = [
    (0x016EDE, bytes.fromhex("c8 05"), bytes.fromhex("cb cb")),
    (0x038535, bytes.fromhex("c8 05"), bytes.fromhex("cb cb")),
    (0x0396B4, bytes.fromhex("c9 1e"), bytes.fromhex("ca 1e")),
]

# Stock GF1 v1.22 Standard Matrix & Hue offsets (read from user's own GF1__122.bin)
GF1_STD_MAT_OFF   = 0x7FA240  # 32 bytes (16B Standard Day @ 7FA240 + 16B Standard Warm @ 7FA250)
GF1_STD_HUE_D_OFF = 0x7FA340  # 24 bytes (Standard Day)
GF1_STD_HUE_W_OFF = 0x7FA360  # 24 bytes (Standard Warm)
GF1_LOOKS_MAGIC = 0x4B314647  # "GF1K"
GF1_LOOKS_REC_SIZE = 256

# Protected Flash regions that must NEVER be altered (except version header at 0x0006A0..0x0006B3)
PROTECTED_REGIONS = [
    (0x00000000, 0x00010000, "boot vectors & early startup"),
    (0x000B9A00, 0x000BA500, "boot key-combo handlers"),
    (0x000C7000, 0x000C8D00, "NOR flash writer & recovery loader"),
    (0x00760000, 0x00800000, "reserved region & factory EEPROM/calibration"),
]


def unb64z(s: str) -> bytes:
    return zlib.decompress(base64.b64decode(s))


def version_to_filename(ver_str: str) -> str:
    maj, mn = ver_str.split(".")
    return f"GF1__{int(maj)}{int(mn):02d}.bin"


def next_version(ver_str: str) -> str:
    maj, mn = [int(x) for x in ver_str.split(".")]
    mn += 1
    if mn >= 100:
        maj += 1
        mn = 0
    return f"{maj}.{mn:02d}"


def apply_version_header(img: bytearray, ver_str: str, upd_ver: int) -> set:
    bcd = parse_version_bcd(ver_str)
    img[VER_HDR_OFF:VER_HDR_OFF + 2] = bcd
    struct.pack_into("<H", img, VER_UPD_OFF1, upd_ver)
    struct.pack_into("<H", img, VER_UPD_OFF2, upd_ver)
    return {
        VER_HDR_OFF, VER_HDR_OFF + 1,
        VER_UPD_OFF1, VER_UPD_OFF1 + 1,
        VER_UPD_OFF2, VER_UPD_OFF2 + 1,
    }


def apply_jp_lang_patch(img: bytearray) -> set:
    touched = set()
    for off, expected, replacement in JP_LANG_PATCHES:
        actual = bytes(img[off:off + len(expected)])
        if actual != expected:
            raise SystemExit(
                f"REFUSING: unexpected bytes at 0x{VMA + off:08X}: "
                f"got {actual.hex()}, expected {expected.hex()}"
            )
        img[off:off + len(replacement)] = replacement
        for i in range(len(replacement)):
            touched.add(off + i)
    return touched


def write_and_verify_firmware(
    out_path: str,
    patched_img: bytes,
    stock_img: bytes,
    allowed_offsets: set,
    expected_ver_bcd: bytes,
    expected_upd_ver: int,
    label: str,
) -> str:
    """Frame, write to disk, read back independently, and run a 7-layer integrity audit."""
    framed = frame(patched_img)
    with open(out_path, "wb") as f:
        f.write(framed)

    disk = open(out_path, "rb").read()
    expected_size = (IMAGE_SIZE // DATA + 1) * REC
    assert len(disk) == expected_size, f"{label}: size mismatch {len(disk)} != {expected_size}"

    rb_img, rb_tr, bad_recs = parse(disk)
    assert not bad_recs, f"{label}: {len(bad_recs)} bad check words!"
    assert rb_tr == compute_trailer(rb_img), f"{label}: 16-column trailer mismatch!"
    assert rb_img == patched_img, f"{label}: disk read-back mismatch!"

    ver_offsets = {
        VER_HDR_OFF, VER_HDR_OFF + 1,
        VER_UPD_OFF1, VER_UPD_OFF1 + 1,
        VER_UPD_OFF2, VER_UPD_OFF2 + 1,
    }
    diff_offsets = {i for i in range(IMAGE_SIZE) if rb_img[i] != stock_img[i]}
    unexpected = sorted(diff_offsets - allowed_offsets)
    assert not unexpected, (
        f"{label}: {len(unexpected)} UNEXPECTED changed bytes "
        f"(first at 0x{VMA + unexpected[0]:08X})!"
    )
    for lo, hi, desc in PROTECTED_REGIONS:
        hits = [i for i in diff_offsets if lo <= i < hi and i not in ver_offsets]
        assert not hits, f"{label}: protected region touched ({desc}, first at 0x{VMA + hits[0]:08X})!"

    assert rb_img[VER_HDR_OFF:VER_HDR_OFF + 2] == expected_ver_bcd
    assert struct.unpack_from("<H", rb_img, VER_UPD_OFF1)[0] == expected_upd_ver
    assert struct.unpack_from("<H", rb_img, VER_UPD_OFF2)[0] == expected_upd_ver

    return hashlib.sha256(disk).hexdigest()


def build_looks_bin(looks_tpl: dict, stock_img: bytes) -> bytes:
    """Reconstruct GF1LOOKS.BIN using stock GF1 standard hue from user's own GF1__122.bin."""
    count = looks_tpl["count"]
    rec_size = looks_tpl["rec_size"]
    assert rec_size == GF1_LOOKS_REC_SIZE
    body = bytearray(unb64z(looks_tpl["body_b64z"]))
    assert len(body) == count * rec_size

    std_mat = stock_img[GF1_STD_MAT_OFF:GF1_STD_MAT_OFF + 32]
    std_hue = (
        stock_img[GF1_STD_HUE_D_OFF:GF1_STD_HUE_D_OFF + 24]
        + stock_img[GF1_STD_HUE_W_OFF:GF1_STD_HUE_W_OFF + 24]
    )
    assert len(std_mat) == 32 and len(std_hue) == 48

    for idx in looks_tpl.get("std_mat_indices", []):
        off = idx * rec_size + 0x88
        body[off:off + 32] = std_mat

    for idx in looks_tpl.get("std_hue_indices", []):
        off = idx * rec_size + 0xA8
        body[off:off + 48] = std_hue

    crc = zlib.crc32(body) & 0xFFFFFFFF
    fnv = fnv1a32(body)
    hdr = struct.pack(
        "<IHHIII12s",
        GF1_LOOKS_MAGIC,
        1,
        rec_size,
        count,
        crc,
        fnv,
        b"\x00" * 12,
    )
    blob = hdr + bytes(body)
    sha = hashlib.sha256(blob).hexdigest()
    assert f"{crc:08x}" == looks_tpl["expected_final_crc32"], "GF1LOOKS.BIN CRC-32 mismatch"
    assert f"{fnv:08x}" == looks_tpl["expected_final_fnv1a"], "GF1LOOKS.BIN FNV-1a mismatch"
    assert sha == looks_tpl["expected_final_sha256"], "GF1LOOKS.BIN SHA-256 mismatch"
    return blob


def main():
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    ap.add_argument(
        "stock_fw",
        nargs="?",
        default="GF1__122.bin",
        help="Path to stock Panasonic GF1 v1.22 firmware (GF1__122.bin or Panasonic's GF1__122.zip; default: ./GF1__122.bin)",
    )
    ap.add_argument(
        "--jp",
        action="store_true",
        help="Japanese (JDM) GF1 mode: apply 5-byte All-Languages unlock to both mod & restore firmware",
    )
    # Firmware version registry (NEVER reuse or lower upd_ver on future Flash-loader releases!):
    #   Stock v1.22 : 0x0030 (GF1__122.bin)
    #   Mod v1.0.x  : 0x0031 (GF1__123.bin), Restore: 0x0032 (GF1__124.bin)
    #   Next Flash  : 0x0033 (GF1__125.bin), Restore: 0x0034 (GF1__126.bin)
    ap.add_argument(
        "--version",
        default="1.23",
        help="Modded firmware display version BCD (default: 1.23 -> GF1__123.bin)",
    )
    ap.add_argument(
        "--restore-version",
        default=None,
        help="Stock restore display version BCD (default: mod version + 0.01, e.g. 1.24)",
    )
    ap.add_argument(
        "--upd-ver",
        type=lambda s: int(s, 0),
        default=0x0031,
        help="Internal updater revision u16 (stock=0x0030, default=0x0031; use e.g. 0x1004 for PTool bodies)",
    )
    ap.add_argument(
        "--out",
        default=os.path.join(ROOT_DIR, "out"),
        help="Output directory (default: ./out)",
    )
    ap.add_argument(
        "--no-restore",
        action="store_true",
        help="Skip building the stock restore firmware (GF1__124.bin)",
    )
    args = ap.parse_args()

    if not (0x0031 <= args.upd_ver <= 0xFFFE):
        raise SystemExit(f"--upd-ver must be between 0x0031 and 0xFFFE (got 0x{args.upd_ver:X})")

    restore_ver = args.restore_version or next_version(args.version)
    restore_upd_ver = args.upd_ver + 1

    if not os.path.isfile(args.stock_fw):
        raise SystemExit(
            f"ERROR: stock firmware not found: {args.stock_fw}\n\n"
            "Panasonic's stock firmware is copyrighted and is not bundled with this tool.\n"
            "Please download DMC-GF1 Firmware Ver. 1.2 (GF1__122.bin) from Panasonic's official site:\n"
            "  https://av.jpn.support.panasonic.com/support/global/cs/dsc/download/fts/dl/gf1.html\n"
            "  (or https://av.jpn.support.panasonic.com/support/global/cs/dsc/download/fts/index.html -> DMC-GF1)\n\n"
            "Then extract GF1__122.bin into this folder (next to build_firmware.py) and re-run:\n"
            "  International GF1 : python build_firmware.py GF1__122.bin\n"
            "  Japanese (JDM) GF1: python build_firmware.py GF1__122.bin --jp"
        )
    if args.stock_fw.lower().endswith(".zip"):
        with zipfile.ZipFile(args.stock_fw, "r") as zf:
            bins = [n for n in zf.namelist() if n.lower().endswith("gf1__122.bin")]
            if not bins:
                raise SystemExit(f"ERROR: no GF1__122.bin found inside {args.stock_fw}")
            raw_stock = zf.read(bins[0])
    else:
        raw_stock = open(args.stock_fw, "rb").read()
    stock_sha = hashlib.sha256(raw_stock).hexdigest()
    if stock_sha != STOCK_SHA256:
        raise SystemExit(
            f"REFUSING: {args.stock_fw} is NOT genuine stock GF1 v1.22 (GF1__122.bin)!\n"
            f"  got SHA-256     : {stock_sha}\n"
            f"  expected SHA-256: {STOCK_SHA256}"
        )
    stock_img, stock_tr, stock_bad = parse(raw_stock)
    if stock_bad or stock_tr != compute_trailer(stock_img) or len(stock_img) != IMAGE_SIZE:
        raise SystemExit("ERROR: stock GF1__122.bin failed internal checksum verification!")

    payload_path = os.path.join(ROOT_DIR, "data", "payload.json")
    with open(payload_path, "r", encoding="utf-8") as f:
        payload = json.load(f)

    sdloader = unb64z(payload["sdloader"]["data_b64z"])
    assert len(sdloader) == payload["sdloader"]["size"]
    assert hashlib.sha256(sdloader).hexdigest() == payload["sdloader"]["sha256"]

    hook_bin = unb64z(payload["hook_bin"]["data_b64z"])
    hook_info = verify_hook(hook_bin)
    assert hook_info["sha256"] == payload["hook_bin"]["sha256"]

    if stock_img[HOOK_PTR_OFF:HOOK_PTR_OFF + 4] != HOOK_PTR_STOCK:
        raise SystemExit("REFUSING: Q.MENU state handler pointer does not match stock v1.22")
    if stock_img[QOPEN_OFF:QOPEN_OFF + 7] != QOPEN_STOCK:
        raise SystemExit("REFUSING: qmenu_open call instruction does not match stock v1.22")
    if any(b != 0xFF for b in stock_img[CAVE_OFF:CAVE_OFF + len(sdloader)]):
        raise SystemExit("REFUSING: Flash code cave @ 0x404F0000 is not all-0xFF!")

    os.makedirs(args.out, exist_ok=True)
    region_label = "Japanese (JDM) + All Languages" if args.jp else "International (Default)"
    print("=== Lumix DMC-GF1 Film Hook Mod Firmware Builder ===")
    print(f"Target Region : {region_label}")
    print(f"Stock Input   : {args.stock_fw} (verified GF1 v1.22)")
    print(f"Output Dir    : {os.path.abspath(args.out)}")
    print()

    # Build modded firmware (GF1__123.bin)
    mod_img = bytearray(stock_img)
    mod_allowed = set()
    mod_img[CAVE_OFF:CAVE_OFF + len(sdloader)] = sdloader
    mod_allowed.update(range(CAVE_OFF, CAVE_OFF + len(sdloader)))
    mod_img[HOOK_PTR_OFF:HOOK_PTR_OFF + 4] = HOOK_PTR_NEW
    mod_allowed.update(range(HOOK_PTR_OFF, HOOK_PTR_OFF + 4))
    mod_img[QOPEN_OFF:QOPEN_OFF + 7] = QOPEN_NEW
    mod_allowed.update(range(QOPEN_OFF, QOPEN_OFF + 7))
    if args.jp:
        mod_allowed.update(apply_jp_lang_patch(mod_img))
    mod_allowed.update(apply_version_header(mod_img, args.version, args.upd_ver))

    mod_name = version_to_filename(args.version)
    mod_path = os.path.join(args.out, mod_name)
    mod_sha = write_and_verify_firmware(
        mod_path,
        bytes(mod_img),
        stock_img,
        mod_allowed,
        parse_version_bcd(args.version),
        args.upd_ver,
        mod_name,
    )
    mod_changed = sum(1 for a, b in zip(mod_img, stock_img) if a != b)
    print(f"[OK] {mod_name:<14} v{args.version} (upd_ver=0x{args.upd_ver:04X}) | "
          f"{mod_changed} bytes changed | SHA-256: {mod_sha[:16]}...")

    # Build stock restore firmware (GF1__124.bin)
    if not args.no_restore:
        rst_img = bytearray(stock_img)
        rst_allowed = set()
        if args.jp:
            rst_allowed.update(apply_jp_lang_patch(rst_img))
        rst_allowed.update(apply_version_header(rst_img, restore_ver, restore_upd_ver))

        rst_name = version_to_filename(restore_ver)
        rst_path = os.path.join(args.out, rst_name)
        rst_sha = write_and_verify_firmware(
            rst_path,
            bytes(rst_img),
            stock_img,
            rst_allowed,
            parse_version_bcd(restore_ver),
            restore_upd_ver,
            rst_name,
        )
        rst_changed = sum(1 for a, b in zip(rst_img, stock_img) if a != b)
        print(f"[OK] {rst_name:<14} v{restore_ver} (upd_ver=0x{restore_upd_ver:04X}) | "
              f"{rst_changed} bytes changed (stock restore) | SHA-256: {rst_sha[:16]}...")

    # Write & verify SD-resident GF1HOOK.BIN
    hook_path = os.path.join(args.out, "GF1HOOK.BIN")
    with open(hook_path, "wb") as f:
        f.write(hook_bin)
    rb_hook = verify_hook(open(hook_path, "rb").read())
    assert rb_hook["sha256"] == hook_info["sha256"]
    print(f"[OK] {'GF1HOOK.BIN':<14} {rb_hook['file_size']:,} B (code={rb_hook['code_size']:,} B, "
          f"CRC32={rb_hook['crc32']:08X}) | SHA-256: {rb_hook['sha256'][:16]}...")

    # Reconstruct, write & verify SD-resident GF1LOOKS.BIN
    looks_bin = build_looks_bin(payload["looks_template"], stock_img)
    looks_path = os.path.join(args.out, "GF1LOOKS.BIN")
    with open(looks_path, "wb") as f:
        f.write(looks_bin)
    rb_looks = open(looks_path, "rb").read()
    assert rb_looks == looks_bin
    looks_sha = hashlib.sha256(rb_looks).hexdigest()
    print(f"[OK] {'GF1LOOKS.BIN':<14} {len(rb_looks):,} B ({payload['looks_template']['count']} film recipes) "
          f"| SHA-256: {looks_sha[:16]}...")

    print()
    print("All checksums, trailers, and protected-region audits PASSED.")
    print("Next steps:")
    print(f"  1. Copy ONLY {mod_name} to the root of a freshly formatted SD card and flash via Playback.")
    print(f"  2. After reboot, delete {mod_name} from the SD card.")
    print("  3. Copy GF1HOOK.BIN and GF1LOOKS.BIN to the root of your SD card.")
    print("  4. In Live View, hold Q.MENU briefly (~0.3s) to open the Film Hook overlay!")


if __name__ == "__main__":
    main()
