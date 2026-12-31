#!/usr/bin/env python3
r"""
build_payload.py - Developer helper to bundle compiled GF1 Film Hook binaries and
looks data into data/payload.json (100% free of Panasonic copyrighted firmware bytes).

Zero-Panasonic-Bytes guarantee:
  - gf1_sdloader.bin and GF1HOOK.BIN are 100% original MN10300 code compiled from src/.
  - For GF1LOOKS.BIN, any look whose 48-byte hue_warm/hue_day table matches GF1 v1.22's
    factory Standard hue (0x407FA340 + 0x407FA360) has those 48 bytes zeroed in payload.json
    and its record index saved in "std_hue_indices". At build time, build_firmware.py copies
    those 48 bytes straight from the user's own GF1__122.bin and recomputes the CRC-32/FNV-1a.

Usage (after `make all`):
  python tools/build_payload.py \
      --sdloader build/gf1_sdloader.bin \
      --hook     build/GF1HOOK.BIN \
      --looks    path/to/GF1LOOKS.BIN \
      --gf1      path/to/GF1__122.bin \
      --out      data/payload.json
"""
import argparse
import base64
import hashlib
import json
import os
import struct
import zlib

from gf1_frame import parse as deframe_gf1, compute_trailer, STOCK_SHA256
from pack_hook import verify_bytes as verify_hook, fnv1a32

GF1_LOOKS_MAGIC = 0x4B314647  # "GF1K"
GF1_LOOKS_HDR_SIZE = 32
GF1_LOOKS_REC_SIZE = 256

# Stock GF1 v1.22 factory colour table offsets (inside 8 MiB image)
GF1_STD_TONE_OFF  = 0x7FA08C  # 72 bytes (14 exp + 28 u16 deltas + 2 pad)
GF1_STD_MAT_OFF   = 0x7FA240  # 32 bytes (16B Standard Day @ 7FA240 + 16B Standard Warm @ 7FA250)
GF1_STD_HUE_D_OFF = 0x7FA340  # 24 bytes (Standard Day)
GF1_STD_HUE_W_OFF = 0x7FA360  # 24 bytes (Standard Warm)


def b64z(data: bytes) -> str:
    return base64.b64encode(zlib.compress(data, level=9)).decode("ascii")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--sdloader", required=True, help="Compiled build/gf1_sdloader.bin")
    ap.add_argument("--hook", required=True, help="Packed build/GF1HOOK.BIN")
    ap.add_argument("--looks", required=True, help="Source GF1LOOKS.BIN (63 looks)")
    ap.add_argument("--gf1", required=True, help="Stock GF1__122.bin (for Panasonic-byte audit only)")
    ap.add_argument("--rename-brand", action="append", default=[], help="Optional OLD=NEW brand rename")
    ap.add_argument("--out", default="data/payload.json", help="Output JSON bundle path")
    args = ap.parse_args()

    # 1. Read & verify compiled SD-Loader and GF1HOOK.BIN
    sdloader = open(args.sdloader, "rb").read()
    assert 64 < len(sdloader) <= 0x20000, f"unexpected sdloader size {len(sdloader)}"

    hook_bin = open(args.hook, "rb").read()
    hook_info = verify_hook(hook_bin)

    # 2. Read stock GF1__122.bin to audit against verbatim Panasonic bytes
    gf1_raw = open(args.gf1, "rb").read()
    gf1_sha = hashlib.sha256(gf1_raw).hexdigest()
    assert gf1_sha == STOCK_SHA256, f"GF1__122.bin SHA-256 mismatch: {gf1_sha}"
    gf1_img, gf1_tr, gf1_bad = deframe_gf1(gf1_raw)
    assert not gf1_bad and gf1_tr == compute_trailer(gf1_img)

    std_tone = gf1_img[GF1_STD_TONE_OFF:GF1_STD_TONE_OFF + 72]
    std_mat  = gf1_img[GF1_STD_MAT_OFF:GF1_STD_MAT_OFF + 32]
    std_hue  = (gf1_img[GF1_STD_HUE_D_OFF:GF1_STD_HUE_D_OFF + 24] +
                gf1_img[GF1_STD_HUE_W_OFF:GF1_STD_HUE_W_OFF + 24])
    assert len(std_hue) == 48

    # 3. Read & verify input GF1LOOKS.BIN, apply optional brand renames, scrub stock hue
    looks_raw = open(args.looks, "rb").read()
    magic, ver, rec_sz, count, crc, fnv, _ = struct.unpack_from("<IHHIII12s", looks_raw, 0)
    assert magic == GF1_LOOKS_MAGIC and ver == 1 and rec_sz == GF1_LOOKS_REC_SIZE
    assert len(looks_raw) == GF1_LOOKS_HDR_SIZE + count * GF1_LOOKS_REC_SIZE
    body = bytearray(looks_raw[GF1_LOOKS_HDR_SIZE:])
    assert (zlib.crc32(body) & 0xFFFFFFFF) == crc
    assert fnv1a32(body) == fnv

    brand_map = {}
    for spec in args.rename_brand:
        old_b, new_b = spec.split("=", 1)
        brand_map[old_b.strip().lower()] = new_b.strip()

    renamed_brands = []
    std_mat_indices = []
    std_hue_indices = []

    final_body = bytearray(body)
    for i in range(count):
        off = i * GF1_LOOKS_REC_SIZE
        brand = bytes(final_body[off + 0x08:off + 0x18]).split(b"\x00", 1)[0].decode("ascii", "replace")
        name  = bytes(final_body[off + 0x18:off + 0x38]).split(b"\x00", 1)[0].decode("ascii", "replace")
        if brand.strip().lower() in brand_map:
            target = brand_map[brand.strip().lower()]
            final_body[off + 0x08:off + 0x18] = target.encode("ascii")[:15].ljust(16, b"\x00")
            renamed_brands.append((i, name, target))

    # Compute exact expected final GF1LOOKS.BIN (as build_firmware.py will reconstruct it)
    final_crc = zlib.crc32(final_body) & 0xFFFFFFFF
    final_fnv = fnv1a32(final_body)
    final_hdr = struct.pack("<IHHIII12s", GF1_LOOKS_MAGIC, 1, GF1_LOOKS_REC_SIZE,
                            count, final_crc, final_fnv, b"\x00" * 12)
    final_looks_sha = hashlib.sha256(final_hdr + final_body).hexdigest()

    # Scrub any verbatim Panasonic bytes from the stored template body
    scrubbed_body = bytearray(final_body)
    for i in range(count):
        off = i * GF1_LOOKS_REC_SIZE
        rec_tone = bytes(scrubbed_body[off + 0x40:off + 0x88])
        rec_mat  = bytes(scrubbed_body[off + 0x88:off + 0xA8])
        rec_hue  = bytes(scrubbed_body[off + 0xA8:off + 0xD8])
        assert rec_tone != std_tone, f"record #{i} matches verbatim GF1 stock tone curve!"
        if rec_mat == std_mat:
            scrubbed_body[off + 0x88:off + 0xA8] = b"\x00" * 32
            std_mat_indices.append(i)
        if rec_hue == std_hue:
            scrubbed_body[off + 0xA8:off + 0xD8] = b"\x00" * 48
            std_hue_indices.append(i)

    assert std_mat not in scrubbed_body
    assert std_hue not in scrubbed_body

    payload = {
        "format_version": 1,
        "target_firmware": "GF1__122.bin",
        "stock_sha256": STOCK_SHA256,
        "sdloader": {
            "vma": 0x404F0000,
            "size": len(sdloader),
            "sha256": hashlib.sha256(sdloader).hexdigest(),
            "data_b64z": b64z(sdloader),
        },
        "hook_bin": {
            "filename": "GF1HOOK.BIN",
            "size": len(hook_bin),
            "code_size": hook_info["code_size"],
            "crc32": f"{hook_info['crc32']:08x}",
            "fnv1a": f"{hook_info['fnv1a']:08x}",
            "sha256": hook_info["sha256"],
            "data_b64z": b64z(hook_bin),
        },
        "looks_template": {
            "filename": "GF1LOOKS.BIN",
            "count": count,
            "rec_size": GF1_LOOKS_REC_SIZE,
            "std_mat_indices": std_mat_indices,
            "std_hue_indices": std_hue_indices,
            "expected_final_crc32": f"{final_crc:08x}",
            "expected_final_fnv1a": f"{final_fnv:08x}",
            "expected_final_sha256": final_looks_sha,
            "body_b64z": b64z(bytes(scrubbed_body)),
        },
    }

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "w", encoding="utf-8", newline="\n") as f:
        json.dump(payload, f, indent=2)
        f.write("\n")

    print(f"[OK] Wrote {args.out} ({os.path.getsize(args.out)} bytes)")
    print(f"     sdloader   : {len(sdloader)} B (sha256 {payload['sdloader']['sha256'][:16]}...)")
    print(f"     GF1HOOK    : {len(hook_bin)} B (sha256 {hook_info['sha256'][:16]}...)")
    print(f"     GF1LOOKS   : {count} looks (renamed {len(renamed_brands)} brands: {renamed_brands})")
    print(f"     Zero-Pana  : scrubbed 48B stock hue from {len(std_hue_indices)} records {std_hue_indices}")
    print(f"     Final SHA  : {final_looks_sha}")


if __name__ == "__main__":
    main()
