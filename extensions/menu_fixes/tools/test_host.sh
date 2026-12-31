#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
upstream=$(realpath "$1")
build=$(realpath "$2")
cc -std=c99 -O2 -Wall -Wextra -Werror -I"$build/src" "$here/tests/test_menu_ui.c" -o "$build/test_menu_ui"
"$build/test_menu_ui"
# Compile the untouched original renderer with renamed exports. Synthetic
# ROM font and the upstream recipe template are used solely as test fixtures.
cc -std=c99 -O2 -Wall -Wextra -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast \
  -Dosd_on_flip=reference_osd_on_flip -Dosd_install_flip_hook=reference_osd_install_flip_hook \
  -Dosd_request_redraw=reference_osd_request_redraw -Dosd_clear_hook_band=reference_osd_clear_hook_band \
  -Dosd_draw_hook=reference_osd_draw_hook -Dosd_draw_error_banner=reference_osd_draw_error_banner \
  -Dosd_flip_hook_trampoline=reference_osd_flip_hook_trampoline \
  -c "$upstream/src/hook/osd.c" -o "$build/reference_osd.o"
python3 - "$upstream/data/payload.json" "$build/looks.raw" <<'PY'
import base64,json,sys,zlib
from pathlib import Path
t=json.load(open(sys.argv[1]))['looks_template']
b=zlib.decompress(base64.b64decode(t['body_b64z']))
assert len(b)==63*256
Path(sys.argv[2]).write_bytes(b)
PY
cc -std=c99 -O2 -Wall -Wextra -Werror -I"$build/src" "$here/tests/test_menu_osd.c" "$build/reference_osd.o" -o "$build/test_menu_osd"
"$build/test_menu_osd" "$build/looks.raw"
