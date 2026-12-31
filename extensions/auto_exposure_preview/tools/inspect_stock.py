#!/usr/bin/env python3
"""Read-only GF1 v1.22 inspection, never creates a firmware image."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

STOCK_SHA = "c100997454c731a79c22995376ef893af01c5fd562bfc15527b4bda02681b9b3"
SIZE = 0x800000
RECORD = struct.Struct(">17H")
WORDS = struct.Struct(">16H")
FLASH_BASE = 0x40000000
FLASH_PTR0 = 0x4D1E6C
RAM_PTR0 = 0x741211CC
STATE_COUNT = 0x59

def decode_frame(raw, image_size=SIZE):
    if image_size <= 0 or image_size % 32:
        raise ValueError("image_size must be a positive multiple of 32")
    if len(raw) != (image_size // 32 + 1) * 34:
        raise ValueError("unexpected firmware size")
    image = bytearray(image_size)
    columns = [0] * 16
    for i in range(image_size // 32):
        offset = i * 34
        words = RECORD.unpack_from(raw, offset)
        if sum(words) & 0xFFFF:
            raise ValueError(f"bad record checksum {i}")
        for n, w in enumerate(words[:16]):
            columns[n] = (columns[n] + w) & 0xFFFF
        image[i*32:i*32+32] = raw[offset:offset+32]
    trailer = RECORD.unpack_from(raw, len(raw)-34)
    if sum(trailer) & 0xFFFF or any((a+b)&0xFFFF for a,b in zip(columns,trailer[:16])):
        raise ValueError("bad trailer")
    return bytes(image)

def inspect_image(image):
    if len(image) != SIZE:
        raise ValueError("incorrect unpacked image size")
    rows = []
    for s in range(STATE_COUNT):
        off = FLASH_PTR0 + 8*s
        ptr = struct.unpack_from("<I",image,off)[0]
        rows.append({"state": f"0x{s:02x}", "flash_slot":f"0x{FLASH_BASE+off:08x}",
                     "ram_slot":f"0x{RAM_PTR0+8*s:08x}", "handler":f"0x{ptr:08x}"})
    if rows[1]["handler"] != "0x4003f960" or rows[0x27]["handler"] != "0x4004bcdf":
        raise ValueError("state table differs from known v1.22 upstream profile")
    return rows

def call_target(image, addr, base=FLASH_BASE):
    off = addr - base
    if off < 0 or off + 7 > len(image):
        raise ValueError("call address out of range")
    op = image[off]
    if op == 0xCD:  # PC-relative 16-bit call
        rel = struct.unpack_from("<h",image,off+1)[0]
    elif op == 0xDD:  # PC-relative 32-bit call
        rel = struct.unpack_from("<i",image,off+1)[0]
    else:
        raise ValueError(f"unexpected call instruction at {addr:#x}")
    return (addr + rel) & 0xFFFFFFFF

def inspect_preview(image):
    key_table = 0x3656E0
    expected = {0x40:0x4002644A, 0x80:0x40026573}
    keys={struct.unpack_from("<I",image,key_table+16*i)[0]:
          struct.unpack_from("<I",image,key_table+16*i+12)[0]
          for i in range(19)}
    for mask, addr in expected.items():
        if keys.get(mask) != addr:
            raise ValueError("stock preview key dispatch table mismatch")
    sites = {
        0x400266C1:0x4001FDDE,  # Preview button -> initial preview
        0x400266D2:0x4001FE66,  # Preview button -> exit
        0x400264D8:0x4001FE28,  # DISPLAY -> shutter-effect toggle
        0x4001FE0F:0x40031574,  # preview enter -> preview command
        0x4001FE51:0x40031574,  # toggle -> preview command
        0x4001FE66:0x400315BC,  # preview exit -> stop command
    }
    for pc, dest in sites.items():
        if call_target(image,pc)!=dest:
            raise ValueError(f"preview call target mismatch at {pc:#x}")
    return {"key_handlers":{f"0x{k:x}":f"0x{v:08x}" for k,v in expected.items()},
            "call_sites":{f"0x{k:08x}":f"0x{v:08x}" for k,v in sites.items()},
            "status":"stock key path and call targets verified; in-camera behavior not tested"}

# Exact instruction/dispatch anchors. These verify static evidence, not a
# runtime contract or camera behavior. No proprietary code is emitted.
DIAL_TABLE = 0x40367764
DIAL_ENTRIES = {0x10:0x40030E9F, 0x11:0x40030ECC, 0x12:0x40030EDB}
EXPOSURE_CALLS = {
    0x40026C35:0x40030E25,
    0x40030F01:0x400309BA,
    0x40030F0B:0x40030915,
    0x40030975:0x40024C1C,
    0x40030A15:0x40024ADD,
    0x40031592:0x400C6D71,
    0x400315E1:0x400C6D71,
}
# (address, two-byte MN10300 opcode, little-endian 32-bit operand)
FIELD_ANCHORS = {
    0x4001F1FC:(0xA8FC,0x7412E7F4),
    0x4003097C:(0x83FC,0x7412FAA2),
    0x40030A1C:(0x83FC,0x7412FAA0),
    0x4004D4AC:(0x86FC,0x7412F992),
    0x40014F99:(0x8AFC,0x7412FA5B),
    0x4003158A:(0xCDFC,0x1320A),
    0x400315D9:(0xCDFC,0x1320B),
}

def inspect_exposure(image):
    if len(image) != SIZE:
        raise ValueError("incorrect unpacked image size")
    for mode, target in DIAL_ENTRIES.items():
        addr = DIAL_TABLE + 4*(mode-11)
        if struct.unpack_from("<I", image, addr-FLASH_BASE)[0] != target:
            raise ValueError(f"rear dial table mismatch for mode {mode:#x}")
    for pc, dest in EXPOSURE_CALLS.items():
        if call_target(image,pc) != dest:
            raise ValueError(f"exposure call mismatch at {pc:#x}")
    for pc, expected in FIELD_ANCHORS.items():
        if struct.unpack_from("<HI",image,pc-FLASH_BASE) != expected:
            raise ValueError(f"exposure instruction mismatch at {pc:#x}")
    if image[0x1F202:0x1F204] != bytes((0xA0, 0x12)):
        raise ValueError("manual mode comparison differs")
    return {
        "rear_dial_table": {f"0x{k:x}":f"0x{v:08x}" for k,v in DIAL_ENTRIES.items()},
        "call_sites": {f"0x{k:08x}":f"0x{v:08x}" for k,v in EXPOSURE_CALLS.items()},
        "operand_anchors": {f"0x{k:08x}":f"0x{v[1]:08x}" for k,v in FIELD_ANCHORS.items()},
        "candidate_fields": {"still_M_mode":"0x12", "Av_code":"0x7412FAA0",
                             "Tv_code":"0x7412FAA2", "ISO_code":"0x7412F992"},
        "status": "exact static anchors verified; candidate semantics and native execution untested",
    }

# Mailbox 28, message-to-task routing, and downstream state stores.
ISP_FLASH_CALLS={
    0x400315B2:0x7BC470D2,0x40031601:0x7BC470D2,
    0x400B3003:0x7BC47172,0x400B36DC:0x400B4829,
    0x400B486A:0x7BC4F294,
}
ISP_DISPATCH={
    0x404A01AC:(10,0x400B3162),0x404A01B4:(11,0x400B316B),
}
ISP_OVERLAY_ANCHORS={
    0x7BC4F2A0:(0x81FC,0x74278FAC),
    0x7BC4F2E9:(0x81FC,0x74275B04),
    0x7BC4F33C:(0x81FC,0x74278FA8),
    0x7BC4F345:(0x81FC,0x74278FA8),
    0x7BC4F368:(0x81FC,0x74278FA8),
    0x7BC4F370:(0x81FC,0x74278FA8),
}
def inspect_isp(image):
    if len(image)!=SIZE: raise ValueError("incorrect unpacked image size")
    for pc,dest in ISP_FLASH_CALLS.items():
        if call_target(image,pc)!=dest: raise ValueError(f"ISP call mismatch {pc:#x}")
    for addr,expected in ISP_DISPATCH.items():
        if struct.unpack_from("<II",image,addr-FLASH_BASE)!=expected:
            raise ValueError(f"ISP mailbox route mismatch {addr:#x}")
    overlay=image[0x510000:0x6AB900]
    for pc,expected in ISP_OVERLAY_ANCHORS.items():
        if struct.unpack_from("<HI",overlay,pc-0x7BC00000)!=expected:
            raise ValueError(f"ISP overlay state anchor mismatch {pc:#x}")
    if call_target(overlay,0x7BC4911D,0x7BC00000)!=0x7BC4F2B5:
        raise ValueError("ISP loop caller mismatch")
    return {"mailbox":28,"message_ids":["0x1320A","0x1320B"],
            "requested_mode":"0x74278FAC","applied_mode_candidate":"0x74278FA8",
            "pipeline_state_candidate":"0x74275B04",
            "status":"static routing and stores verified; brightness output still untested"}

# Feedback block crossing from image task to UI (not a calibrated meter).
SMOOTH_FLASH_CALLS = {0x4001D3D2:0x7BC46A49, 0x4001D44F:0x400249CF,
                      0x4001D4CB:0x400250FB}
SMOOTH_OVERLAY_CALLS = {0x7BC46984:0x7BC46F54, 0x7BC46A98:0x7BC46F54}
SMOOTH_FLASH_ANCHORS = {
    0x4001D437:(0xA5FC,0x74132B88), 0x4001D441:(0xACFC,0x74132B90),
    0x4001D447:(0xADFC,0x74132B92), 0x4001D454:(0xAEFC,0x74132B94),
    0x4001D463:(0xAEFC,0x74132B96), 0x4001D4AA:(0xAEFC,0x74132B8E),
    0x4001D4BB:(0xAEFC,0x74132B9A), 0x4001D4C3:(0xAEFC,0x74132BA4),
    0x4001F217:(0x82FC,0x7412E881),
}
SMOOTH_OVERLAY_ANCHORS = {
    0x7BC4697C:(0xDCFC,0x74275414), 0x7BC46A90:(0xDDFC,0x74275414),
    0x7BC46989:(0xA5FC,0x7427561C), 0x7BC46A80:(0xA5FC,0x7427561C),
}
def inspect_smooth_feedback(image):
    if len(image)!=SIZE: raise ValueError("incorrect unpacked image size")
    overlay=image[0x510000:0x6AB900]
    for buf,base,calls,anchors in (
        (image,FLASH_BASE,SMOOTH_FLASH_CALLS,SMOOTH_FLASH_ANCHORS),
        (overlay,0x7BC00000,SMOOTH_OVERLAY_CALLS,SMOOTH_OVERLAY_ANCHORS)):
        for pc,dest in calls.items():
            if call_target(buf,pc,base)!=dest:
                raise ValueError(f"feedback call mismatch {pc:#x}")
        for pc,expected in anchors.items():
            if struct.unpack_from("<HI",buf,pc-base)!=expected:
                raise ValueError(f"feedback operand mismatch {pc:#x}")
    return {
        "image_feedback_block":"0x74275414", "ui_feedback_block":"0x74132B88",
        "byte_count":32, "update_mask":"0x200",
        "status":"feedback transport verified statically; EV interpretation, source age and display-only gain unresolved",
    }

# Second feedback block (0x400 update) and existing display adjustment path.
# This verifies native stores/destinations but never accesses a running device.
DISPLAY_FLASH_CALLS = {
    0x40029FCA:0x4002499C, 0x400249BC:0x4010855D,
    0x40107B0B:0x40107E7A, 0x40107F13:0x40194A40,
    0x40107F52:0x7BCACF38, 0x40194A35:0x40194AA6,
}
DISPLAY_FLASH_ANCHORS = {
    0x40017EB4:(0xACFC,0x74132BB4), 0x40017EC5:(0x82FC,0x7412E87C),
    0x40107E23:(0xAEFC,0x7400BCF4), 0x40107ECD:(0xACFC,0x7400BCC6),
    0x40107F07:(0x81FC,0x742BC7EC),
    0x40194A4E:(0x83FC,0x9C000F18), 0x40194ACB:(0x83FC,0x9C000F10),
}
DISPLAY_OVERLAY_CALLS = {
    0x7BC600BF:0x7BC5ED4D, 0x7BC600E8:0x7BC5ED92,
    0x7BC60932:0x7BC5ED4D, 0x7BC469AD:0x7BC46F54,
    0x7BC46AB5:0x7BC46F54, 0x7BCACF45:0x40194A35,
}
DISPLAY_OVERLAY_ANCHORS = {
    0x7BC600C4:(0x82FC,0x74275DBE), 0x7BC59CD8:(0xA9FC,0x74275DBE),
    0x7BC59CDF:(0x87FC,0x74275DF6), 0x7BC4AF0F:(0xACFC,0x74275DF6),
    0x7BC4AF18:(0x83FC,0x74276F18), 0x7BC46AAD:(0xDDFC,0x74275434),
    0x7BCACF39:(0x81FC,0x742BC790), 0x7BCACD20:(0xA8FC,0x7412C340),
}
DISPLAY_FLASH_BYTES = {
    0x40107E5A:bytes((0xA5,104)), 0x40107E62:bytes((0xA5,56)),
}
DISPLAY_OVERLAY_BYTES = {
    0x7BC5ED87:bytes((0x2D,0,1)), # divisor 256
    0x7BC5ED96:bytes((0xA5,9)), 0x7BC5EDA1:bytes((0xA5,0xF7)),
    0x7BC6093B:bytes((0x85,3)), # inverse conversion divides by 3
}

def inspect_display_meter(image):
    if len(image) != SIZE: raise ValueError("incorrect unpacked image size")
    overlay=image[0x510000:0x6AB900]
    for buf,base,calls,anchors,checks in (
        (image,FLASH_BASE,DISPLAY_FLASH_CALLS,DISPLAY_FLASH_ANCHORS,DISPLAY_FLASH_BYTES),
        (overlay,0x7BC00000,DISPLAY_OVERLAY_CALLS,DISPLAY_OVERLAY_ANCHORS,DISPLAY_OVERLAY_BYTES)):
        for pc,dest in calls.items():
            if call_target(buf,pc,base)!=dest: raise ValueError(f"display/meter call mismatch {pc:#x}")
        for pc,expected in anchors.items():
            if struct.unpack_from("<HI",buf,pc-base)!=expected:
                raise ValueError(f"display/meter operand mismatch {pc:#x}")
        for pc,expected in checks.items():
            if buf[pc-base:pc-base+len(expected)]!=expected:
                raise ValueError(f"display/meter arithmetic anchor mismatch {pc:#x}")
    return {
        "meter_feedback":"0x74132BB4", "meter_ui":"0x7412E87C",
        "meter_unit_candidate":"signed thirds-of-stop", "clipped_stock_range":[-9,9],
        "output_contrast_shadow":"0x742BC790", "output_brightness_shadow":"0x742BC7EC",
        "stock_lcd_contrast_limits":[56,104],
        "status":"static path to display control registers verified; polarity, exclusivity, response and safe write sequencing unverified",
    }


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("firmware",type=Path)
    args=p.parse_args()
    raw=args.firmware.read_bytes()
    sha=hashlib.sha256(raw).hexdigest()
    if sha!=STOCK_SHA:
        raise SystemExit("Refusing: not the exact official GF1__122.bin (SHA-256 mismatch)")
    image=decode_frame(raw)
    rows=inspect_image(image)
    print(json.dumps({"stock_sha256":sha,
                      "unpacked_sha256":hashlib.sha256(image).hexdigest(),
                      "state_table":rows,
                      "preview":inspect_preview(image),
                      "exposure":inspect_exposure(image),
                      "isp":inspect_isp(image),
                      "smooth_feedback":inspect_smooth_feedback(image),
                      "display_meter":inspect_display_meter(image),
                      "status":"static tables and preview call sites verified; native adapter still unverified"},
                     indent=2))
if __name__ == "__main__":
    main()
