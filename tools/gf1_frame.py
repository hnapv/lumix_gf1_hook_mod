#!/usr/bin/env python3
r"""
gf1_frame.py - Container & checksum tool for Panasonic DMC-GF1 firmware (GF1__xxx.bin).

GF1__xxx.bin container ("34-byte framed plaintext"):
  * 262,145 records x 34 bytes = 8,912,930 bytes (0x880022).
  * Records 0..262,143: 32 bytes of raw 8 MiB flash image + 2-byte BE check word:
        check = (-sum(16 BE uint16 words)) & 0xFFFF   (checked at 0x400C82C8)
  * Record 262,144 (34-byte trailer):
        bytes 0..31  : 16 BE uint16 column sums: (-sum_i(rec[i][k])) & 0xFFFF for k=0..15
                       (accumulated at 0x400C8695, verified all-zero at 0x400C86BE)
        bytes 32..33 : standard per-record check word (algebraically == sum16BE(image))
  * Flashed via normal Playback SD updater (preserves 0x7F0000..0x7FBFFF factory calibration).

Usage:
  python tools/gf1_frame.py verify   GF1__122.bin
  python tools/gf1_frame.py deframe  GF1__122.bin GF1_image.bin
  python tools/gf1_frame.py selftest GF1__122.bin
"""
import argparse
import hashlib
import struct
import sys

REC = 34
DATA = 32
VMA = 0x40000000
IMAGE_SIZE = 0x800000
STOCK_SHA256 = "c100997454c731a79c22995376ef893af01c5fd562bfc15527b4bda02681b9b3"
VER_HDR_OFF = 0x0006A0   # 0x400006A0: 22 01 = v1.22 (display BCD)
VER_UPD_OFF1 = 0x0006A2  # 0x400006A2: 30 00 = internal updater revision u16 LE
VER_UPD_OFF2 = 0x0006B2  # 0x400006B2: 30 00 = internal updater revision mirror u16 LE
VER_PRM_OFF = 0x7F0000   # 0x407F0000: 22 01 'Pana' (EEPROM parameter block - never touch)


def sum16be(buf: bytes) -> int:
    n = len(buf) // 2
    return sum(struct.unpack(f">{n}H", buf[:n * 2])) & 0xFFFF


def check_word(data32: bytes) -> int:
    return (-sum16be(data32)) & 0xFFFF


def compute_trailer(image: bytes) -> bytes:
    """Compute the exact 34-byte 16-column BE u16 checksum trailer."""
    if len(image) % DATA:
        raise ValueError("image must be a multiple of 32 bytes")
    acc = [0] * 16
    for i in range(0, len(image), DATA):
        w = struct.unpack_from(">16H", image, i)
        for k in range(16):
            acc[k] = (acc[k] + w[k]) & 0xFFFF
    t32 = struct.pack(">16H", *[(-x) & 0xFFFF for x in acc])
    return t32 + struct.pack(">H", check_word(t32))


def parse(raw: bytes):
    """Deframe a 34-byte framed GF1__xxx.bin and verify every record check word."""
    if len(raw) % REC:
        raise ValueError(f"size {len(raw)} is not a multiple of 34 - not a GF1 firmware file")
    n = len(raw) // REC
    bad = [i for i in range(n) if sum16be(raw[i * REC:(i + 1) * REC]) != 0]
    image = b"".join(raw[i * REC:i * REC + DATA] for i in range(n - 1))
    trailer = raw[(n - 1) * REC:]
    return image, trailer, bad


def frame(image: bytes) -> bytes:
    """Frame an 8 MiB raw GF1 flash image into a 34-byte framed GF1__xxx.bin."""
    if len(image) % DATA:
        raise ValueError("image must be a multiple of 32 bytes")
    out = bytearray()
    for i in range(0, len(image), DATA):
        d = image[i:i + DATA]
        out += d + struct.pack(">H", check_word(d))
    out += compute_trailer(image)
    return bytes(out)


def parse_version_bcd(ver_str: str) -> bytes:
    """Convert 'X.YY' (e.g. '1.23') into 2-byte GF1 BCD (b'\\x23\\x01')."""
    parts = ver_str.split(".")
    if len(parts) != 2 or not (parts[0].isdigit() and parts[1].isdigit()):
        raise ValueError(f"invalid version {ver_str!r} (expected e.g. 1.23)")
    maj, mn = int(parts[0]), int(parts[1])
    if not (0 <= maj <= 99 and 0 <= mn <= 99):
        raise ValueError(f"version out of BCD range: {ver_str!r}")
    b_min = ((mn // 10) << 4) | (mn % 10)
    b_maj = ((maj // 10) << 4) | (maj % 10)
    return bytes([b_min, b_maj])


def cmd_verify(a):
    raw = open(a.file, "rb").read()
    image, trailer, bad = parse(raw)
    expected_trailer = compute_trailer(image)
    trailer_ok = (trailer == expected_trailer)
    sha = hashlib.sha256(raw).hexdigest()
    print(f"file        : {a.file} ({len(raw)} bytes, sha256 {sha})")
    print(f"stock v1.22 : {'YES' if sha == STOCK_SHA256 else 'no'}")
    print(f"records     : {len(image) // DATA} (+1 trailer), bad check words: {len(bad)} {bad[:8]}")
    print(f"image       : 0x{len(image):X} bytes @ VMA 0x{VMA:08X}, sum16BE=0x{sum16be(image):04X}")
    print(f"trailer     : {trailer.hex()}")
    print(f"16-col sum  : {'EXACT MATCH (all 16 columns == 0)' if trailer_ok else 'MISMATCH!'}")
    vh = image[VER_HDR_OFF:VER_HDR_OFF + 2]
    upd1 = struct.unpack_from("<H", image, VER_UPD_OFF1)[0]
    upd2 = struct.unpack_from("<H", image, VER_UPD_OFF2)[0]
    print(f"version hdr @0x400006A0: {vh.hex(' ')} (BCD {vh[1]:X}.{vh[0]:02X}), upd_ver=0x{upd1:04X}/0x{upd2:04X}")
    ok = (not bad) and trailer_ok
    print(f"RESULT      : {'CONSISTENT' if ok else 'INCONSISTENT - DO NOT FLASH'}")
    return 0 if ok else 1


def cmd_deframe(a):
    image, trailer, bad = parse(open(a.file, "rb").read())
    if bad or trailer != compute_trailer(image):
        raise SystemExit("input failed checksum verification")
    open(a.out, "wb").write(image)
    print(f"wrote {a.out} (0x{len(image):X} bytes)")


def cmd_selftest(a):
    raw = open(a.file, "rb").read()
    image, trailer, bad = parse(raw)
    again = frame(image)
    same = hashlib.sha256(again).hexdigest() == hashlib.sha256(raw).hexdigest()
    print(f"roundtrip bit-exact: {same} (sha256 {hashlib.sha256(again).hexdigest()})")
    return 0 if (same and not bad) else 1


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = p.add_subparsers(dest="cmd", required=True)
    v = s.add_parser("verify"); v.add_argument("file"); v.set_defaults(f=cmd_verify)
    d = s.add_parser("deframe"); d.add_argument("file"); d.add_argument("out"); d.set_defaults(f=cmd_deframe)
    t = s.add_parser("selftest"); t.add_argument("file"); t.set_defaults(f=cmd_selftest)
    a = p.parse_args()
    sys.exit(a.f(a) or 0)


if __name__ == "__main__":
    main()
