from pathlib import Path
import sys, struct, unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from inspect_stock import decode_frame, inspect_image, SIZE, FLASH_PTR0, WORDS, call_target, inspect_preview, FLASH_BASE, inspect_exposure, DIAL_ENTRIES, DIAL_TABLE, EXPOSURE_CALLS, FIELD_ANCHORS, inspect_isp, ISP_FLASH_CALLS, ISP_DISPATCH, ISP_OVERLAY_ANCHORS

from inspect_stock import inspect_smooth_feedback, SMOOTH_FLASH_CALLS, SMOOTH_OVERLAY_CALLS, SMOOTH_FLASH_ANCHORS, SMOOTH_OVERLAY_ANCHORS

from inspect_stock import (inspect_display_meter, DISPLAY_FLASH_CALLS, DISPLAY_OVERLAY_CALLS,
                           DISPLAY_FLASH_ANCHORS, DISPLAY_OVERLAY_ANCHORS,
                           DISPLAY_FLASH_BYTES, DISPLAY_OVERLAY_BYTES)

def frame_test(data):
    sums = [0]*16
    out = bytearray()
    for i in range(0,len(data),32):
        block=data[i:i+32]
        words=WORDS.unpack(block)
        for j,w in enumerate(words): sums[j]=(sums[j]+w)&0xffff
        out += block + struct.pack(">H",(-sum(words))&0xffff)
    tr=tuple((-s)&0xffff for s in sums)
    out += struct.pack(">17H",*tr,(-sum(tr))&0xffff)
    return bytes(out)

class TestInspection(unittest.TestCase):
    def test_roundtrip(self):
        data=bytes(range(64))
        self.assertEqual(decode_frame(frame_test(data),64),data)
    def test_bad_checksum(self):
        raw=bytearray(frame_test(bytes(range(64))))
        raw[3]^=1
        with self.assertRaises(ValueError): decode_frame(raw,64)
    def test_bad_trailer(self):
        raw=bytearray(frame_test(bytes(range(64))))
        raw[-34:-2]=bytes(32)
        raw[-2:]=bytes(2)
        with self.assertRaises(ValueError): decode_frame(raw,64)
    def test_state_table(self):
        image=bytearray(SIZE)
        struct.pack_into("<I",image,FLASH_PTR0+8,0x4003F960)
        struct.pack_into("<I",image,FLASH_PTR0+8*0x27,0x4004BCDF)
        rows=inspect_image(image)
        self.assertEqual(rows[1]["ram_slot"],"0x741211d4")
        self.assertEqual(rows[0x27]["ram_slot"],"0x74121304")
        self.assertEqual(len(rows),89)
        with self.assertRaises(ValueError): inspect_image(bytes(SIZE))
    def test_native_call(self):
        image=bytearray(16)
        image[0]=0xCD
        struct.pack_into("<h",image,1,-5)
        self.assertEqual(call_target(image,FLASH_BASE),FLASH_BASE-5)
        image[0]=0xDD
        struct.pack_into("<i",image,1,0x10000)
        self.assertEqual(call_target(image,FLASH_BASE),FLASH_BASE+0x10000)
        image[0]=0
        with self.assertRaises(ValueError): call_target(image,FLASH_BASE)
    def test_preview_profile(self):
        image=bytearray(SIZE)
        for i,(mask,dest) in enumerate([(0x40,0x4002644A),(0x80,0x40026573)]):
            struct.pack_into("<4I",image,0x3656E0+16*i,mask,1,1,dest)
        for pc,dest in [(0x400266C1,0x4001FDDE),(0x400266D2,0x4001FE66),
                        (0x400264D8,0x4001FE28),(0x4001FE0F,0x40031574),
                        (0x4001FE51,0x40031574),(0x4001FE66,0x400315BC)]:
            off=pc-FLASH_BASE
            image[off]=0xDD
            struct.pack_into("<i",image,off+1,dest-pc)
        self.assertEqual(len(inspect_preview(image)["call_sites"]),6)
        image[0x266C1]=0
        with self.assertRaises(ValueError): inspect_preview(image)
    def test_exposure_anchors(self):
        image=bytearray(SIZE)
        for mode,target in DIAL_ENTRIES.items():
            struct.pack_into("<I",image,DIAL_TABLE-FLASH_BASE+4*(mode-11),target)
        for pc,dest in EXPOSURE_CALLS.items():
            image[pc-FLASH_BASE]=0xDD
            struct.pack_into("<i",image,pc-FLASH_BASE+1,dest-pc)
        for pc,anchor in FIELD_ANCHORS.items():
            struct.pack_into("<HI",image,pc-FLASH_BASE,*anchor)
        image[0x1F202:0x1F204]=bytes((0xA0,0x12))
        self.assertEqual(inspect_exposure(image)["candidate_fields"]["still_M_mode"], "0x12")
        for off in (DIAL_TABLE-FLASH_BASE+4*(0x12-11),
                    0x3097C,0x31592,0x1F202):
            image[off]^=1
            with self.assertRaises(ValueError): inspect_exposure(image)
            image[off]^=1
    def test_isp_chain(self):
        image=bytearray(SIZE)
        for pc,dest in ISP_FLASH_CALLS.items():
            off=pc-FLASH_BASE
            image[off]=0xDD
            struct.pack_into("<i",image,off+1,dest-pc)
        for pc,expected in ISP_DISPATCH.items():
            struct.pack_into("<II",image,pc-FLASH_BASE,*expected)
        for pc,expected in ISP_OVERLAY_ANCHORS.items():
            struct.pack_into("<HI",image,pc-0x7BC00000+0x510000,*expected)
        pc=0x7BC4911D; off=pc-0x7BC00000+0x510000
        image[off]=0xDD
        struct.pack_into("<i",image,off+1,0x7BC4F2B5-pc)
        self.assertEqual(inspect_isp(image)["mailbox"],28)
        image[0x510000+0x4F2A0]^=1
        with self.assertRaises(ValueError): inspect_isp(image)
    def test_smooth_feedback(self):
        image=bytearray(SIZE)
        for base,offset,calls,anchors in (
            (FLASH_BASE,0,SMOOTH_FLASH_CALLS,SMOOTH_FLASH_ANCHORS),
            (0x7BC00000,0x510000,SMOOTH_OVERLAY_CALLS,SMOOTH_OVERLAY_ANCHORS)):
            for pc,dest in calls.items():
                off=offset+pc-base
                image[off]=0xDD
                struct.pack_into("<i",image,off+1,dest-pc)
            for pc,anchor in anchors.items():
                struct.pack_into("<HI",image,offset+pc-base,*anchor)
        self.assertEqual(inspect_smooth_feedback(image)["byte_count"],32)
        for off in [0x1D437,0x1D3D2,0x510000+0x4697C,0x510000+0x46A98]:
            image[off]^=1
            with self.assertRaises(ValueError): inspect_smooth_feedback(image)
            image[off]^=1
    def test_display_meter(self):
        image=bytearray(SIZE)
        for base,offset,calls,anchors,checks in (
            (FLASH_BASE,0,DISPLAY_FLASH_CALLS,DISPLAY_FLASH_ANCHORS,DISPLAY_FLASH_BYTES),
            (0x7BC00000,0x510000,DISPLAY_OVERLAY_CALLS,DISPLAY_OVERLAY_ANCHORS,DISPLAY_OVERLAY_BYTES)):
            for pc,dest in calls.items():
                off=offset+pc-base
                image[off]=0xDD
                struct.pack_into("<i",image,off+1,dest-pc)
            for pc,anchor in anchors.items():
                struct.pack_into("<HI",image,offset+pc-base,*anchor)
            for pc,expected in checks.items():
                off=offset+pc-base
                image[off:off+len(expected)]=expected
        self.assertEqual(inspect_display_meter(image)["clipped_stock_range"],[-9,9])
        for off in (0x17EB4,0x107F13,0x194ACB,0x510000+0x600BF,
                    0x510000+0x5ED96,0x510000+0x4AF18):
            image[off]^=1
            with self.assertRaises(ValueError): inspect_display_meter(image)
            image[off]^=1
if __name__=="__main__": unittest.main()
