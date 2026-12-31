#!/usr/bin/env python3
r"""
build_native_exe.py - Compiles 100% Native Offline Windows GF1_Film_Studio.exe
(Pure .NET WinForms + GDI+ — ZERO browser, ZERO Edge, ZERO HTTP server, ZERO internet!).

Usage:
  python studio_native/build_native_exe.py
"""
import argparse
import gzip
import json
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

NATIVE_DIR = Path(__file__).resolve().parent
REPO_DIR = NATIVE_DIR.parent
TOOLS_DIR = REPO_DIR / "tools"
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import gf1_frame


def make_ico_bytes() -> bytes:
    """Generate 32x32 32-bit RGBA .ico of a gold 35mm GF1 film canister."""
    W, H = 32, 32
    px = bytearray(W * H * 4)

    def set_px(x, y, r, g, b, a=255):
        if 0 <= x < W and 0 <= y < H:
            off = ((H - 1 - y) * W + x) * 4
            px[off:off + 4] = bytes([b, g, r, a])

    def rect(x0, y0, w, h, r, g, b):
        for yy in range(y0, y0 + h):
            for xx in range(x0, x0 + w):
                set_px(xx, yy, r, g, b)

    for y in range(W):
        for x in range(H):
            dx = max(0, abs(x - 15.5) - 11.5)
            dy = max(0, abs(y - 15.5) - 11.5)
            if dx * dx + dy * dy <= 16.5:
                set_px(x, y, 22, 25, 34)

    rect(11, 4, 8, 3, 210, 216, 228)
    rect(6, 7, 18, 3, 82, 92, 110)
    rect(24, 12, 4, 13, 38, 44, 56)
    for sy in (14, 18, 22):
        rect(25, sy, 2, 2, 200, 208, 220)
    rect(7, 10, 17, 12, 229, 169, 60)
    rect(7, 22, 17, 4, 210, 68, 62)
    rect(9, 10, 2, 16, 252, 224, 148)
    rect(22, 10, 2, 16, 130, 88, 24)
    rect(6, 26, 18, 3, 82, 92, 110)

    bih = struct.pack("<IiiHHIIiiII", 40, W, H * 2, 1, 32, 0, len(px), 0, 0, 0, 0)
    img_data = bih + bytes(px) + bytes(((W + 31) // 32) * 4 * H)
    return struct.pack("<HHH", 0, 1, 1) + struct.pack("<BBBBHHII", W, H, 0, 0, 1, 32, len(img_data), 22) + img_data


def extract_gf1_ref(gf1_path: Path) -> bytes:
    img, _, bad = gf1_frame.parse(gf1_path.read_bytes())
    assert not bad, "Invalid GF1__122.bin"
    tone = img[0x7FA08C:0x7FA08C + 70]
    widths = []
    for b in tone[:14]:
        widths.extend([b & 0xF, (b >> 4) & 0xF])
    ref = {
        "toneWidths": widths,
        "toneDeltas": list(struct.unpack_from("<28H", tone, 14)),
        "matDay": list(struct.unpack_from("<8h", img, 0x7FA240)),
        "matWarm": list(struct.unpack_from("<8h", img, 0x7FA250)),
        "hueDayA": list(struct.unpack_from("<12b", img, 0x7FA340)),
        "hueDayB": list(struct.unpack_from("<12b", img, 0x7FA340 + 12)),
        "hueWarmA": list(struct.unpack_from("<12b", img, 0x7FA360)),
        "hueWarmB": list(struct.unpack_from("<12b", img, 0x7FA360 + 12)),
    }
    return json.dumps(ref, separators=(",", ":")).encode("utf-8")


def find_csc() -> str:
    for p in [
        r"C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe",
        r"C:\Windows\Microsoft.NET\Framework\v4.0.30319\csc.exe",
    ]:
        if os.path.isfile(p):
            return p
    raise SystemExit("ERROR: Windows .NET csc.exe not found")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--looks", default=str(REPO_DIR / "out" / "GF1LOOKS.BIN"))
    ap.add_argument("--gf1", default=None)
    ap.add_argument("--out", default=str(REPO_DIR / "out" / "GF1_Film_Studio.exe"))
    ap.add_argument("--no-embed", action="store_true",
                    help="Build clean standalone EXE without embedding any GF1LOOKS.BIN or GF1__122.bin reference")
    args = ap.parse_args()

    out_exe = Path(args.out)
    out_exe.parent.mkdir(parents=True, exist_ok=True)
    csc = find_csc()

    looks_bytes = None
    ref_bytes = None
    gf1_path = None
    if not args.no_embed:
        looks_bytes = Path(args.looks).read_bytes() if args.looks and os.path.isfile(args.looks) else None
        gf1_path = Path(args.gf1) if args.gf1 else None
        if not gf1_path:
            for cand in [
                REPO_DIR / "GF1__122.bin",
                REPO_DIR.parent / "lumix-gf1-firmware-tools-main" / "GF1__122.bin",
            ]:
                if cand.is_file():
                    gf1_path = cand
                    break
        ref_bytes = extract_gf1_ref(gf1_path) if (gf1_path and gf1_path.is_file()) else None

    with tempfile.TemporaryDirectory() as td:
        td = Path(td)
        ico = td / "studio.ico"
        ico.write_bytes(make_ico_bytes())

        res_flags = []
        if looks_bytes:
            lgz = td / "default_looks.bin.gz"
            lgz.write_bytes(gzip.compress(looks_bytes, 9))
            res_flags.append(f"/resource:{lgz},default_looks.bin.gz")
        if ref_bytes:
            rgz = td / "gf1_ref.json.gz"
            rgz.write_bytes(gzip.compress(ref_bytes, 9))
            res_flags.append(f"/resource:{rgz},gf1_ref.json.gz")

        cmd = [
            csc,
            "/nologo",
            "/optimize+",
            "/target:winexe",
            f"/win32icon:{ico}",
            f"/out:{out_exe}",
            "/reference:System.dll",
            "/reference:System.Drawing.dll",
            "/reference:System.Windows.Forms.dll",
            *res_flags,
            str(NATIVE_DIR / "Gf1Engine.cs"),
            str(NATIVE_DIR / "StudioControls.cs"),
            str(NATIVE_DIR / "MainForm.cs"),
        ]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            print(r.stdout)
            print(r.stderr)
            raise SystemExit(f"csc.exe failed with code {r.returncode}")

    print(f"[OK] Built 100% NATIVE OFFLINE {out_exe} ({out_exe.stat().st_size:,} bytes)")
    print(f"     Embedded LOOKS : {len(looks_bytes):,} B" if looks_bytes else "     Embedded LOOKS : none")
    print(f"     Embedded REF   : {len(ref_bytes):,} B (from {gf1_path.name})" if ref_bytes else "     Embedded REF   : fallback")


if __name__ == "__main__":
    main()
