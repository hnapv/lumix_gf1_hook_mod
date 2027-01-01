# GF1 Film Hook v1.0.1 — Menu Fix M5 (experimental SD runtime)

**Hardware-informed display fix, not an Auto Exposure Preview release.
No flash update.** Requires installed Film Hook v1.0.1 SD loader.
Japanese GF1 test: M2 fixed first-press/double-step; M3 reported M3F
and flicker; M4 diagnostic showed a native mode-1 rotation switching
getter from 0x1064D000 to 0x106CB900 and submitting that address.
M3 wrongly excluded this mode. M5 permits verified mode 0 or 1.

## Changes
- Preserve M2 key-lock ownership, phase decoding and repeat handling.
- Preserve identical prior Film Hook appearance/63 looks except OFF
  title (STOCK M5D if validated hidden-bank path was used; M5F if fallback).
- Match both native plane-0 display-channel RAM address shadows;
  require stable known 360/361 x 240 geometry, stride 384, bank and
  pending-clear state. Check both original six-byte RAM patch signatures.
- Use native rotation/publish. Only force rotation and copy the known
  offscreen old native OSD when stock would otherwise reuse visible
  bank. Normal native rotation needs no extra copy. Never intentionally
  write a known visible/pending bank on the checked path.
- Do not trigger a repeated full redraw from offset-only callbacks when
  no menu content changed. Unknown/unsupported native modes retain M2.
  No raw LCD register, plane-1, ISP, sensor or flash modifications.
- M5 is based on one measured native transition; it does not prove
  actual scanout completion, nor that this fixes all native redraw
  flicker. Forced bank copies may affect responsiveness in some modes.

## Install/test (Vietnamese)
1. Tắt GF1. Sao lưu GF1HOOK.BIN (giữ bản M2 để phục hồi).
2. Chép GF1HOOK.BIN mới vào gốc SD; giữ GF1LOOKS.BIN.
   Không chép firmware thân máy, không chọn Update Firmware.
3. Bật máy, giữ Q.MENU; chọn OFF STOCK. Báo chữ STOCK M5D hay STOCK M5F.
4. Để menu yên 10 giây, rồi đổi cuộn từng bước và nhanh liên tục.
   Báo còn nhấp nháy ở bên phải hoặc toàn menu không; có chậm thao tác không;
   MENU/SET một lần có thoát không. Nếu vẫn nhấp nháy, thử tắt histogram
   gốc trong menu Custom nếu đang bật và so sánh. Có thể gửi clip nếu cần.
5. Nếu có bất thường, tắt máy và thay lại GF1HOOK.BIN của M2.
   Không cần cập nhật firmware thân máy.

## Rebuild
```sh
python3 tools/prepare_menu.py --upstream /path/to/original-v1.0.1 --out /tmp/gf1menu
bash tools/test_host.sh /path/to/original-v1.0.1 /tmp/gf1menu
make -C /tmp/gf1menu CROSS=/path/to/am33_2.0-linux-
```
The preparation script checks exact upstream source hashes, creates a new
directory and never copies the flash loader/builder. ELF and payload are
validated against existing SD-loader limits. See docs/analysis.md.
