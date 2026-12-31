#!/usr/bin/env python3
"""Prepare isolated menu-only SD source from audited upstream v1.0.1.
No flash loader, stock firmware, exposure diagnostics, or original repo edits.
"""
from pathlib import Path
import argparse, hashlib, shutil, subprocess

ROOT=Path(__file__).resolve().parents[1]
ANCHORS_V101 = {'LICENSE': 'f59e44a78e2227f8c6ce3832d8a84b5f271a4cf67e553daf954b3bb745add236',
 'Makefile': '881b871c52a0a05d8306c02c25237ef53af1d65ca33ea5426460db2dc01d308b',
 'src/colour/colour.c': '9cb4f70866cf3ef5954a7a4dd327105ae3d8f93359e2d1384aee0d23092b89e2',
 'src/colour/colour.h': '7df7a65fda8df012cec92949fab3584b08190826ced11d1cb7be141cef352114',
 'src/gf1_hook.ld': '53bb2a95677a82ca0cea82228f480216a0c12e12170602fb131240a2e0f3ed45',
 'src/hook/hook_trampolines.S': '21fb2dd39d636842878149fac823844cd16a46b476a0415616e0b24a2f0b39e3',
 'src/hook/hook_ui.c': 'fd67b5822d6fbc2c879d9211502d6c3e5699e536dc8096b7c2871596971dd290',
 'src/hook/hook_ui.h': '8a52916eeee7f79f3bf85ee9d114ef61fc16a7ff142e24aea2618ac8a32af154',
 'src/hook/osd.c': '8ca7a21462586b5c4f8be6a0a4badd53d7494631167205dbffe15a2f9ee6046b',
 'src/hook/osd.h': '066dd4b8abea09971dd6c22de2bfaacc1ed892a081c05deb4e85b7cbe9608b5c',
 'src/loader/sdloader.h': '4e26689099bc17a2f582a83b4f7f26d976b1add37471c913b972f61af50f73f2',
 'src/platform/gf1_abi.S': 'cec0fcbd02a73cdfa645d6d9bc82d79f3cf8fe3621ec8e02e86ec93ed1f1bfd9',
 'src/platform/gf1_abi.h': '8fd0dc05a26eb595e6ecca85dd8eec75959dd1f85b9b6d517c5d1c07bd5874e3',
 'src/platform/gf1_v122.h': 'a059529e6836b2a4dcdebd4105d94a628a78568254e26f982b6f0a038c02c86b',
 'src/platform_syms.ld': '7ab2d0a3e79e6c00b49ddd7b60e08e310a5dade8a4f20f32b4c862dd591f30f8',
 'tools/pack_hook.py': 'd150da1ae5705d5292d172840a9b32631bffb15935204643441c6e55b70a11d9'}

def prepare(upstream,out):
    upstream=upstream.resolve(strict=True)
    out=out.resolve()
    if out.exists() or out==upstream or upstream in out.parents:
        raise ValueError("choose new output directory outside upstream")
    sources={}
    for name,expected in ANCHORS_V101.items():
        p=upstream/name
        if not p.is_file() or p.is_symlink():
            raise ValueError("missing or symlinked upstream file: "+name)
        text=p.read_text(encoding="utf-8")
        if hashlib.sha256(text.encode("utf-8")).hexdigest()!=expected:
            raise ValueError("unreviewed upstream change: "+name)
        sources[name]=text
    out.mkdir(parents=False)
    try:
        for name,text in sources.items():
            p=out/name
            p.parent.mkdir(parents=True,exist_ok=True)
            p.write_bytes(text.encode("utf-8"))
        subprocess.run(["patch","--batch","--forward","--fuzz=0","-p1","-i",
                        str(ROOT/"patches/v1.0.1-menu.patch")],
                       cwd=out,check=True)
        shutil.copyfile(ROOT/"Makefile.sd",out/"Makefile")
        shutil.copyfile(ROOT/"tools/verify_elf.py",out/"tools/verify_elf.py")
        p=out/"src/gf1_hook.ld"
        text=p.read_text()
        assert text.count("INCLUDE platform_syms.ld")==1
        p.write_text(text.replace("INCLUDE platform_syms.ld",
            'ASSERT(SIZEOF(.bss) == 0, "Menu payload requires initialized data")\nINCLUDE platform_syms.ld'))
    except BaseException:
        shutil.rmtree(out)
        raise
    print(f"Prepared menu-fix-only source: {out}")

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--upstream",type=Path,required=True)
    p.add_argument("--out",type=Path,required=True)
    a=p.parse_args()
    try: prepare(a.upstream,a.out)
    except (OSError,ValueError,subprocess.CalledProcessError) as e: p.exit(1,f"Refusing: {e}\n")

if __name__=="__main__": main()
