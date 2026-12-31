#!/usr/bin/env python3
r"""
build_exe.py - Build standalone Windows GF1_Film_Studio.exe using built-in .NET csc.exe.

Bundles index.html + app.css + gf1_engine.js + app.js into a single gzip-compressed
resource embedded inside GF1_Film_Studio.exe, together with a custom 35mm film canister
icon and (optionally) your locally built GF1LOOKS.BIN & GF1 v1.22 reference calibration.

Usage:
  python studio/build_exe.py
  python studio/build_exe.py --looks out/GF1LOOKS.BIN --gf1 path/to/GF1__122.bin
"""
import argparse
import gzip
import json
import os
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

STUDIO_DIR = Path(__file__).resolve().parent
REPO_DIR = STUDIO_DIR.parent
TOOLS_DIR = REPO_DIR / "tools"
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import gf1_frame


def make_ico_bytes() -> bytes:
    """Generate a crisp 32x32 32-bit RGBA Windows .ico depicting a gold 35mm GF1 film canister."""
    W, H = 32, 32
    px = bytearray(W * H * 4)  # BGRA bottom-up for BMP DIB

    def set_px(x, y, r, g, b, a=255):
        if 0 <= x < W and 0 <= y < H:
            row = H - 1 - y
            off = (row * W + x) * 4
            px[off:off + 4] = bytes([b, g, r, a])

    def rect(x0, y0, w, h, r, g, b, a=255):
        for yy in range(y0, y0 + h):
            for xx in range(x0, x0 + w):
                set_px(xx, yy, r, g, b, a)

    # Rounded dark badge background
    for y in range(W):
        for x in range(H):
            dx = max(0, abs(x - 15.5) - 11.5)
            dy = max(0, abs(y - 15.5) - 11.5)
            if dx * dx + dy * dy <= 16.5:
                set_px(x, y, 22, 25, 34, 255)

    # Top spool hub
    rect(11, 4, 8, 3, 210, 216, 228)
    # Top steel cap
    rect(6, 7, 18, 3, 82, 92, 110)
    # Right 35mm film leader with 3 sprocket holes
    rect(24, 12, 4, 13, 38, 44, 56)
    for sy in (14, 18, 22):
        rect(25, sy, 2, 2, 200, 208, 220)
    # Gold canister body + crimson bottom band
    rect(7, 10, 17, 12, 229, 169, 60)
    rect(7, 22, 17, 4, 210, 68, 62)
    # 3D cylinder highlight & shadow
    rect(9, 10, 2, 16, 252, 224, 148)
    rect(22, 10, 2, 16, 130, 88, 24)
    # Bottom steel cap
    rect(6, 26, 18, 3, 82, 92, 110)

    # BITMAPINFOHEADER (40 bytes), height = 2*H for XOR+AND mask
    bih = struct.pack("<IiiHHIIiiII", 40, W, H * 2, 1, 32, 0, len(px), 0, 0, 0, 0)
    and_mask = bytes(((W + 31) // 32) * 4 * H)
    img_data = bih + bytes(px) + and_mask
    ico_hdr = struct.pack("<HHH", 0, 1, 1)
    ico_ent = struct.pack("<BBBBHHII", W, H, 0, 0, 1, 32, len(img_data), 6 + 16)
    return ico_hdr + ico_ent + img_data


def bundle_single_html() -> bytes:
    html = (STUDIO_DIR / "index.html").read_text(encoding="utf-8")
    css = (STUDIO_DIR / "app.css").read_text(encoding="utf-8")
    eng = (STUDIO_DIR / "gf1_engine.js").read_text(encoding="utf-8")
    app = (STUDIO_DIR / "app.js").read_text(encoding="utf-8")

    html = html.replace('<link rel="stylesheet" href="app.css">', f"<style>\n{css}\n</style>")
    html = html.replace('<script src="gf1_engine.js"></script>', f"<script>\n{eng}\n</script>")
    html = html.replace('<script src="app.js"></script>', f"<script>\n{app}\n</script>")
    return html.encode("utf-8")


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
    candidates = [
        r"C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe",
        r"C:\Windows\Microsoft.NET\Framework\v4.0.30319\csc.exe",
    ]
    for p in candidates:
        if os.path.isfile(p):
            return p
    raise SystemExit("ERROR: Windows .NET csc.exe not found")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--looks", default=str(REPO_DIR / "out" / "GF1LOOKS.BIN"),
                    help="Optional GF1LOOKS.BIN to embed as default 63-slot pack")
    ap.add_argument("--gf1", default=None,
                    help="Optional stock GF1__122.bin to embed exact GF1 ISP reference tables")
    ap.add_argument("--out", default=str(REPO_DIR / "out" / "GF1_Film_Studio.exe"),
                    help="Output Windows .exe path")
    args = ap.parse_args()

    out_exe = Path(args.out)
    out_exe.parent.mkdir(parents=True, exist_ok=True)
    csc = find_csc()

    html_bytes = bundle_single_html()
    looks_bytes = Path(args.looks).read_bytes() if args.looks and os.path.isfile(args.looks) else None

    # Auto-detect local GF1__122.bin if --gf1 not explicitly supplied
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
        ico_path = td / "studio.ico"
        ico_path.write_bytes(make_ico_bytes())

        res_flags = []
        html_gz = td / "studio.html.gz"
        html_gz.write_bytes(gzip.compress(html_bytes, 9))
        res_flags.append(f"/resource:{html_gz},studio.html.gz")

        if looks_bytes:
            lk_gz = td / "default_looks.bin.gz"
            lk_gz.write_bytes(gzip.compress(looks_bytes, 9))
            res_flags.append(f"/resource:{lk_gz},default_looks.bin.gz")

        if ref_bytes:
            rf_gz = td / "gf1_ref.json.gz"
            rf_gz.write_bytes(gzip.compress(ref_bytes, 9))
            res_flags.append(f"/resource:{rf_gz},gf1_ref.json.gz")

        cmd = [
            csc,
            "/nologo",
            "/optimize+",
            "/target:winexe",
            f"/win32icon:{ico_path}",
            f"/out:{out_exe}",
            "/reference:System.dll",
            "/reference:System.Drawing.dll",
            "/reference:System.Windows.Forms.dll",
            *res_flags,
            str(STUDIO_DIR / "launcher.cs"),
        ]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            print(r.stdout)
            print(r.stderr)
            raise SystemExit(f"csc.exe failed with code {r.returncode}")

    print(f"[OK] Built {out_exe} ({out_exe.stat().st_size:,} bytes)")
    print(f"     Embedded HTML  : {len(html_bytes):,} B (gzipped)")
    print(f"     Embedded LOOKS : {len(looks_bytes):,} B" if looks_bytes else "     Embedded LOOKS : none (loads sidecar or blank)")
    print(f"     Embedded REF   : {len(ref_bytes):,} B (from {gf1_path.name})" if ref_bytes else "     Embedded REF   : generic fallback")


if __name__ == "__main__":
    main()
