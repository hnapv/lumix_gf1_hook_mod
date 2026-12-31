from pathlib import Path
import struct, sys, unittest, tempfile, hashlib
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from verify_diag_elf import validate, BASE, LIMIT
from prepare_diag import checked_sources, replace_once, prepare, ANCHORS, ANCHORS_V101

def elf_fixture(machine=89,entry=BASE,addr=BASE,size=4,kind=1):
    # ELF header + two section headers + 4 payload bytes. Synthetic fixture,
    # not target code; used only to test the checker.
    header=b"\x7fELF\x01\x01\x01"+b"\0"*9
    header+=struct.pack("<HHIIIIIHHHHHH",2,machine,1,entry,0,52,0,52,0,0,40,2,0)
    return header+b"\0"*40+struct.pack("<10I",0,kind,6,addr,132,size,0,0,4,0)+b"DATA"

class DiagBuildTests(unittest.TestCase):
    def test_valid_elf(self):
        self.assertEqual(validate(elf_fixture(),b"DATA")["payload_bytes"],4)
    def test_invalid_elf(self):
        for img in [elf_fixture(machine=62),elf_fixture(entry=BASE+4),
                    elf_fixture(addr=LIMIT),elf_fixture(kind=8),
                    elf_fixture(size=9999),b"bad"]:
            with self.assertRaises(ValueError): validate(img,b"DATA")
        with self.assertRaises(ValueError): validate(elf_fixture(),b"DADA")
        with self.assertRaises(ValueError): validate(elf_fixture(),b"DATA"+b"\0")
    def test_exact_anchor(self):
        self.assertEqual(replace_once("abc","b","X"),"aXc")
        for s in ("abcabc","ac"):
            with self.assertRaises(ValueError): replace_once(s,"b","X")
    def test_source_checksum(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp); (p/"file").write_text("abc")
            with patch("prepare_diag.ANCHORS",{"file":hashlib.sha256(b"abc").hexdigest()}):
                self.assertEqual(checked_sources(p),{"file":"abc"})
                (p/"file").write_text("xyz")
                with self.assertRaises(ValueError): checked_sources(p)
    def test_profile_selection(self):
        self.assertEqual(set(ANCHORS),set(ANCHORS_V101))
        self.assertEqual({k for k in ANCHORS if ANCHORS[k]!=ANCHORS_V101[k]},
                         {"src/hook/hook_ui.c","src/loader/sdloader.h"})
        def hashstr(s): return hashlib.sha256(s.encode()).hexdigest()
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            with patch("prepare_diag.ANCHORS",{"a":hashstr("old-a"),"b":hashstr("old-b")}), \
                 patch("prepare_diag.ANCHORS_V101",{"a":hashstr("new-a"),"b":hashstr("new-b")}):
                (p/"a").write_text("new-a"); (p/"b").write_text("new-b")
                self.assertEqual(checked_sources(p,"v1.0.1"),{"a":"new-a","b":"new-b"})
                with self.assertRaises(ValueError): checked_sources(p,"v1.0.0")
                with self.assertRaises(ValueError): checked_sources(p,"v1.0.2")
                (p/"b").write_text("old-b")
                for profile in ("v1.0.0","v1.0.1"):
                    with self.assertRaises(ValueError): checked_sources(p,profile)
    def test_refuse_existing_and_nested(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            with self.assertRaises(ValueError): prepare(p,p)
            with self.assertRaises(ValueError): prepare(p,p/"new")
if __name__=="__main__":unittest.main()
