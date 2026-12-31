#!/usr/bin/env python3
r"""
pack_hook.py - Pack & verify SD-resident A:\GF1HOOK.BIN for the GF1 Flash SD-Loader.

Header format (32 bytes, matches src/loader/sdloader.h gf1_hook_hdr_t):
  +0x00 u32 magic      = 0x48314647 ("GF1H" LE)
  +0x04 u16 version    = 1
  +0x06 u16 flags      = 0
  +0x08 u32 code_size  = len(payload)
  +0x0C u32 entry_vma  = 0x7BD96220
  +0x10 u32 crc32      = IEEE CRC-32(payload)
  +0x14 u32 fnv1a      = FNV-1a-32(payload)
  +0x18 u8  reserved[8]= 0

Usage:
  python tools/pack_hook.py build/gf1_hook_raw.bin build/GF1HOOK.BIN
  python tools/pack_hook.py --verify build/GF1HOOK.BIN
  python tools/pack_hook.py --selftest
"""
import argparse
import hashlib
import struct
import zlib

GF1_HOOK_MAGIC = 0x48314647   # "GF1H" LE
GF1_HOOK_VERSION = 1
GF1_HOOK_ENTRY_VMA = 0x7BD96220
GF1_HOOK_HDR_SIZE = 32
GF1_HOOK_MAX_FILE = 0x5600    # 22,016 bytes (0x7BD96200..0x7BD9B7FF)
GF1_HOOK_MAX_CODE = GF1_HOOK_MAX_FILE - GF1_HOOK_HDR_SIZE


def fnv1a32(data: bytes) -> int:
    h = 0x811C9DC5
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def pack_bytes(code: bytes, entry_vma: int = GF1_HOOK_ENTRY_VMA) -> bytes:
    if len(code) == 0 or len(code) > GF1_HOOK_MAX_CODE:
        raise ValueError(f"code size {len(code)} out of range (1..{GF1_HOOK_MAX_CODE})")
    crc = zlib.crc32(code) & 0xFFFFFFFF
    fnv = fnv1a32(code)
    hdr = struct.pack(
        "<IHHIIII8s",
        GF1_HOOK_MAGIC,
        GF1_HOOK_VERSION,
        0,
        len(code),
        entry_vma,
        crc,
        fnv,
        b"\x00" * 8,
    )
    assert len(hdr) == GF1_HOOK_HDR_SIZE
    return hdr + code


def verify_bytes(blob: bytes) -> dict:
    if len(blob) <= GF1_HOOK_HDR_SIZE or len(blob) > GF1_HOOK_MAX_FILE:
        raise ValueError(f"invalid file size {len(blob)} (expected 33..{GF1_HOOK_MAX_FILE})")
    magic, ver, flags, code_sz, entry_vma, crc, fnv, _ = struct.unpack_from("<IHHIIII8s", blob, 0)
    if magic != GF1_HOOK_MAGIC:
        raise ValueError(f"bad magic 0x{magic:08X} (expected 0x{GF1_HOOK_MAGIC:08X})")
    if ver != GF1_HOOK_VERSION:
        raise ValueError(f"bad version {ver} (expected {GF1_HOOK_VERSION})")
    if entry_vma != GF1_HOOK_ENTRY_VMA:
        raise ValueError(f"bad entry_vma 0x{entry_vma:08X} (expected 0x{GF1_HOOK_ENTRY_VMA:08X})")
    if GF1_HOOK_HDR_SIZE + code_sz != len(blob):
        raise ValueError(f"size mismatch: hdr says 32+{code_sz}, file is {len(blob)}")
    body = blob[GF1_HOOK_HDR_SIZE:]
    got_crc = zlib.crc32(body) & 0xFFFFFFFF
    got_fnv = fnv1a32(body)
    if got_crc != crc:
        raise ValueError(f"CRC-32 mismatch: got 0x{got_crc:08X}, hdr 0x{crc:08X}")
    if got_fnv != fnv:
        raise ValueError(f"FNV-1a mismatch: got 0x{got_fnv:08X}, hdr 0x{fnv:08X}")
    return {
        "file_size": len(blob),
        "code_size": code_sz,
        "entry_vma": entry_vma,
        "crc32": crc,
        "fnv1a": fnv,
        "sha256": hashlib.sha256(blob).hexdigest(),
    }


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("input", nargs="?", help="Raw compiled binary (or GF1HOOK.BIN with --verify)")
    ap.add_argument("output", nargs="?", help="Output GF1HOOK.BIN path")
    ap.add_argument("--verify", action="store_true", help="Verify an existing GF1HOOK.BIN")
    ap.add_argument("--selftest", action="store_true", help="Run internal pack/verify selftest")
    args = ap.parse_args()

    if args.selftest:
        sample = b"\xDC\x00\x00\x00\x00" + bytes(range(256))
        packed = pack_bytes(sample)
        info = verify_bytes(packed)
        bad = bytearray(packed)
        bad[-1] ^= 0x01
        caught = False
        try:
            verify_bytes(bytes(bad))
        except ValueError:
            caught = True
        assert caught, "corruption not detected!"
        print(f"[OK] pack_hook.py selftest PASSED (size={info['file_size']}B, "
              f"CRC32={info['crc32']:08X}, FNV1a={info['fnv1a']:08X}, 1-bit flip caught=True)")
        return

    if args.verify:
        if not args.input:
            raise SystemExit("need GF1HOOK.BIN path for --verify")
        blob = open(args.input, "rb").read()
        info = verify_bytes(blob)
        print(f"[OK] Verified {args.input}: {info['file_size']} B "
              f"(code={info['code_size']} B @ 0x{info['entry_vma']:08X}, "
              f"CRC32={info['crc32']:08X}, FNV1a={info['fnv1a']:08X}, SHA256={info['sha256']})")
        return

    if not args.input or not args.output:
        raise SystemExit("usage: pack_hook.py <raw.bin> <GF1HOOK.BIN>")

    raw = open(args.input, "rb").read()
    packed = pack_bytes(raw)
    open(args.output, "wb").write(packed)
    disk = open(args.output, "rb").read()
    info = verify_bytes(disk)
    assert disk == packed
    print(f"[OK] Packed & verified {args.output}: {info['file_size']} B "
          f"(code={info['code_size']} B @ 0x{info['entry_vma']:08X}, "
          f"CRC32={info['crc32']:08X}, FNV1a={info['fnv1a']:08X}, SHA256={info['sha256']})")


if __name__ == "__main__":
    main()
