#!/usr/bin/env python3
"""Prepare a diagnostic-only SD runtime source tree from reviewed upstream v1.0.0 or v1.0.1.

Never modifies the original repo. Never copies the Flash loader, firmware
builder, stock Panasonic binary or prebuilt runtime. Requires a NEW output dir.
"""
from pathlib import Path
import argparse
import hashlib
import shutil

ROOT=Path(__file__).resolve().parents[1]
# Normalised source hashes (LF); audited v1.0.0 tag.
ANCHORS={
    "Makefile":"881b871c52a0a05d8306c02c25237ef53af1d65ca33ea5426460db2dc01d308b",
    "LICENSE":"f59e44a78e2227f8c6ce3832d8a84b5f271a4cf67e553daf954b3bb745add236",
    "src/hook/hook_trampolines.S":"21fb2dd39d636842878149fac823844cd16a46b476a0415616e0b24a2f0b39e3",
    "src/hook/hook_ui.c":"18b59dddef31eb6b7628d467374d8d430b3f5213fad5bbd286520599ca9714ed",
    "src/hook/hook_ui.h":"8a52916eeee7f79f3bf85ee9d114ef61fc16a7ff142e24aea2618ac8a32af154",
    "src/hook/osd.c":"8ca7a21462586b5c4f8be6a0a4badd53d7494631167205dbffe15a2f9ee6046b",
    "src/hook/osd.h":"066dd4b8abea09971dd6c22de2bfaacc1ed892a081c05deb4e85b7cbe9608b5c",
    "src/colour/colour.c":"9cb4f70866cf3ef5954a7a4dd327105ae3d8f93359e2d1384aee0d23092b89e2",
    "src/colour/colour.h":"7df7a65fda8df012cec92949fab3584b08190826ced11d1cb7be141cef352114",
    "src/platform/gf1_abi.S":"cec0fcbd02a73cdfa645d6d9bc82d79f3cf8fe3621ec8e02e86ec93ed1f1bfd9",
    "src/platform/gf1_abi.h":"8fd0dc05a26eb595e6ecca85dd8eec75959dd1f85b9b6d517c5d1c07bd5874e3",
    "src/platform/gf1_v122.h":"a059529e6836b2a4dcdebd4105d94a628a78568254e26f982b6f0a038c02c86b",
    "src/gf1_hook.ld":"53bb2a95677a82ca0cea82228f480216a0c12e12170602fb131240a2e0f3ed45",
    "src/loader/sdloader.h":"d3384ce729f0923e46c93779918844045e91fc2c134628277a80fef5106adbbf",
    "src/platform_syms.ld":"7ab2d0a3e79e6c00b49ddd7b60e08e310a5dade8a4f20f32b4c862dd591f30f8",
    "tools/pack_hook.py":"d150da1ae5705d5292d172840a9b32631bffb15935204643441c6e55b70a11d9",
}

# v1.0.1 (d5cb1fc2fce56d1b40d2bbe06a6996250913a9ce):
# hook_ui.c comments only; sdloader.h hold-time constants. All other
# checked sources are byte-identical after normalising line endings.
ANCHORS_V101={
    **ANCHORS,
    "src/hook/hook_ui.c":"fd67b5822d6fbc2c879d9211502d6c3e5699e536dc8096b7c2871596971dd290",
    "src/loader/sdloader.h":"4e26689099bc17a2f582a83b4f7f26d976b1add37471c913b972f61af50f73f2",
}

MODULES=("ap_controller.h","gf1_v122_preview_map.h","gf1_preview_probe.h",
         "gf1_preview_probe.c","gf1_diag_text.h","gf1_diag_text.c",
         "gf1_diag_target.h","gf1_diag_target.c","gf1_diag_fb.h","gf1_diag_menu.h")
def replace_once(s,old,new):
    if s.count(old)!=1: raise ValueError("integration anchor mismatch: "+old[:100])
    return s.replace(old,new,1)

def checked_sources(upstream,profile="v1.0.0"):
    if profile=="v1.0.0": anchors=ANCHORS
    elif profile=="v1.0.1": anchors=ANCHORS_V101
    else: raise ValueError("unreviewed upstream profile: "+profile)
    result={}
    for name,expected in anchors.items():
        p=upstream/name
        if not p.is_file() or p.is_symlink(): raise ValueError("missing or symlinked upstream file: "+name)
        s=p.read_text(encoding="utf-8")
        if hashlib.sha256(s.encode("utf-8")).hexdigest()!=expected:
            raise ValueError("unreviewed upstream change: "+name)
        result[name]=s
    return result

def prepare(upstream,out,profile="v1.0.0"):
    upstream=upstream.resolve(strict=True)
    out=out.resolve()
    if out.exists() or out==upstream or upstream in out.parents:
        raise ValueError("choose a new output directory outside upstream")
    data=checked_sources(upstream,profile)
    # Use upstream-compatible ABI/entry/linker/packer; replace the Makefile
    # with a diagnostic-only build. There is no Flash loader target.
    osd=data["src/hook/osd.c"]
    # dev.6.3 retains the NO FILM title diagnostic and adds a small
    # geometry-validated panel only when the original menu is closed.
    osd=replace_once(osd,'#include "osd.h"',
         '#include "osd.h"\n#include "../exposure_diag/gf1_diag_menu.h"\n#include "../exposure_diag/gf1_diag_fb.h"\n#include "../exposure_diag/gf1_v122_preview_map.h"')
    osd=replace_once(osd, 'static void draw_hook_to_fb(uint32_t buf_idx) {',
        (ROOT/"integration/osd_menu_diag.inc").read_text()+"\nstatic void draw_hook_to_fb(uint32_t buf_idx) {")
    osd=replace_once(osd,
        "    int title_max_x = sw - 82;\n    if (st->selected_idx == 0u) {",
        "    int title_max_x = sw - 82;\n"
        "    int diag_title = st->selected_idx == 0u && ap_diag_menu_title(fb, stride, sw, buf_idx);\n"
        "    if (diag_title) { /* diagnostic owns only the existing title */ }\n"
        "    else if (st->selected_idx == 0u) {")
    osd=replace_once(osd, '"STOCK COLOR", CLUT_WHITE', '"D63 FALLBACK", CLUT_WHITE')
    osd=replace_once(osd, "    draw_text18_clipped(fb, stride, sw - 76, HOOK_Y + 4, sw - 4, cnt, CLUT_SILVER);",
        "    if (!diag_title) draw_text18_clipped(fb, stride, sw - 76, HOOK_Y + 4, sw - 4, cnt, CLUT_SILVER);")
    osd=replace_once(osd,
        "void osd_on_flip(void) {\n    hook_state_t *st = HOOK_STATE;\n    if (!st->hook_open) return;\n    draw_hook_to_fb(0u);\n}",
        (ROOT/"integration/osd_live_diag.inc").read_text()+"\nvoid osd_on_flip(void) {\n"
        "    hook_state_t *st = HOOK_STATE;\n"
        "    if (st->hook_open) draw_hook_to_fb(0u);\n"
        "    else ap_diag_live();\n}")
    data["src/hook/osd.c"]=osd
    data["Makefile"]=(ROOT/"integration/Makefile.diag").read_text()
    # Flash loader does not initialise NOLOAD BSS; reject any BSS at link time.
    data["src/gf1_hook.ld"]=replace_once(data["src/gf1_hook.ld"],
       "INCLUDE platform_syms.ld",
       'ASSERT(SIZEOF(.bss) == 0, "Diagnostic payload requires zero BSS")\nINCLUDE platform_syms.ld')
    out.mkdir(parents=False)
    try:
        for name,s in data.items():
            p=out/name;p.parent.mkdir(parents=True,exist_ok=True)
            p.write_bytes(s.encode("utf-8"))
        dst=out/"src/exposure_diag";dst.mkdir()
        for name in MODULES: shutil.copyfile(ROOT/"src/exposure"/name,dst/name)
        shutil.copyfile(ROOT/"LICENSE",out/"LICENSE.auto-preview")
        shutil.copyfile(ROOT/"tools/verify_diag_elf.py",out/"tools/verify_diag_elf.py")
    except BaseException:
        shutil.rmtree(out)
        raise
    print(f"Prepared DIAGNOSTIC-ONLY source tree ({profile}): {out}")

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--upstream",type=Path,required=True)
    p.add_argument("--out",type=Path,required=True)
    p.add_argument("--profile",choices=("v1.0.0","v1.0.1"),default="v1.0.0",
                   help="exact reviewed upstream source version")
    a=p.parse_args()
    try: prepare(a.upstream,a.out,a.profile)
    except (OSError,ValueError) as e: p.exit(1,f"Refusing: {e}\n")
if __name__=="__main__":main()
