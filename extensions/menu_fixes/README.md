# GF1 Film Hook v1.0.1 — Menu Fix M3 (experimental SD runtime)

A separate patch to the original Film Hook v1.0.1. **Not an Auto Exposure
Preview build. No flash update.** Requires the already-installed v1.0.1
SD loader (including Japanese-language-patched bodies). Keep the original
GF1LOOKS.BIN and a backup of the previous GF1HOOK.BIN.

## Changes
- The stock close/restore routine used during Film Hook opening sets the
  native key-lock flag. Release that introduced lock via the stock unlock
  routine only if the previous flag was clear and the expected recording
  state transition has completed. Do not clear pre-existing locks, or
  disable other native checks. Retain the stock exit/restore flow.
- Decode the verified native event phase: 0 = press/detent, 1 = held
  repeat, 2 = release. Process phase 0 immediately; throttle only D-pad
  repeats, consume release and unknown phases. M1 incorrectly treated
  phase 2 as another press, matching the hardware report of double steps.
  Keep the original M1 opening-lock ownership fix.
- Render final pixels into four-row stripes and cache row run-lengths
  in the existing SD module allocation. Present final colors, compare
  existing pixels/words before writing. M2 decodes each complete scanline
  in aligned RAM, reuses identical rows, and compares/writes each 32-bit
  framebuffer word at most once, avoiding split palette-run writes.
  No full-band clear-and-redraw on every display callback.
- M3 additionally hooks the original RAM-only OSD bank rotation at
  0x7BC4736B. In verified normal recording mode, the native driver
  address shadow and pending flag identify a completed front buffer.
  Select the hidden plane-0 bank before stock draws, preserve native OSD
  if stock would otherwise reuse the front bank, and let stock publish
  only after menu drawing. A known pending/unsafe bank is not painted.
  Unrecognized modes keep the M2 presenter. No MMIO, changes to
  display/meter/ISP registers, plane-1 writes, or sensor buffer writes.
- Strictly check the two actual plane-0 framebuffer addresses,
  360/361 x 240 geometry and stride 384 measured on the user's GF1.
  If the original RAM patch cannot be installed, leave stock Q.MENU alone.
- NO FILM title says STOCK M3D when the checked double-buffer path is
  used, or STOCK M3F for the M2 fallback. Both patch signatures must
  match exactly before installing either. The bank path is experimental;
  firmware shadow semantics and timing still require real-camera validation.

## Install/test (Vietnamese)
1. Tắt máy. Sao lưu GF1HOOK.BIN hiện có trên thẻ SD.
2. Chép GF1HOOK.BIN mới vào thư mục gốc thẻ, ghi đè file cũ;
   giữ nguyên GF1LOOKS.BIN. Không chép firmware GF1__123.bin/124.bin,
   không chọn cập nhật firmware.
3. Bật máy; giữ Q.MENU để mở Film Hook. Chọn NO FILM để nhìn chữ STOCK M3D hoặc STOCK M3F.
4. Thả Q.MENU, bấm trái/phải đúng một lần; cuộn Film phải đổi ngay.
   Mở lại và bấm MENU/SET đúng một lần, rồi thử DISPLAY để hủy, vòng xoay
   phía sau, nửa cò chụp và chụp ảnh. Test menu để yên 10 giây,
   thử đổi cuộn liên tục. Báo chữ M3D hay M3F khi chọn NO FILM;
   nếu vẫn nhấp nháy, gửi clip ngắn và nói bị khi để yên hay khi đổi Film.
5. Nếu có lỗi, tắt máy và gỡ/thay GF1HOOK.BIN bằng file cũ, bật lại.
   Không cần flash. Bản M3 mới chỉ được kiểm thử trên máy tính, cần xác
   nhận hai lỗi trên máy thật.

## Rebuild
```sh
python3 tools/prepare_menu.py --upstream /path/to/original-v1.0.1 --out /tmp/gf1menu
bash tools/test_host.sh /path/to/original-v1.0.1 /tmp/gf1menu
make -C /tmp/gf1menu CROSS=/path/to/am33_2.0-linux-
```
The preparation script checks the exact source hashes, applies the patch
to a new directory, and never copies the flash loader/builder. The ELF
and packed payload are validated against the existing SD-loader limits.
See docs/analysis.md for exact-binary evidence and remaining unknowns.
