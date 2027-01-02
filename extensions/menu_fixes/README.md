# GF1 Film Hook v1.0.1 — M7 colour-start diagnostic (SD only)

M6 menu input and histogram fix retained. On real Japanese GF1, M6H was
confirmed flicker-free with the Histogram on, and key inputs were responsive.
New hardware report: the first selected film after power-on does not affect
Live View until half-shutter or a shooting mode change. After half-shutter,
subsequent film choices update immediately. This is not confined to A mode.

M7 is a **diagnostic**, not a colour-start fix. It retains existing colour
recipe writes and M6's RAM guards. It latches two bytes in its own initialized
RAM payload only when the *existing* colour trampoline substitutes a look.
It observes the persistent native colour record's tone pointer; it neither
writes that pointer itself nor injects native events or calls. The temporary
title replaces the roll name; canister graphics and index remain.

Title `M7 P1A1L0C0T0H1` (example; actual bits depend on the camera):
- P: existing colour RAM patch verified by installer.
- A: active recipe pointer equals the validated look-buffer address.
- L: existing colour trampoline substituted a look into the native global
  colour record at 0x74276BC8 at least once since runtime load.
- C: existing colour trampoline substituted a look into some other record
  (including capture stack record) at least once.
- T: native global tone pointer at 0x74276BD0 currently references the look.
- H: M6 histogram guard hit during this menu session.

L and C are latched across menu exit, cleared on reload/power cycle.
T is an instantaneous pointer comparison, not a proof of hardware LUT upload.
No image data, AE/AF parameters, native modes, new native RAM patch sites,
or flash writes are introduced.

## Test on camera (Vietnamese)
1. Tắt máy, sao lưu GF1HOOK.BIN M6. Chép GF1HOOK.BIN M7 vào gốc SD,
   giữ nguyên GF1LOOKS.BIN. Không cập nhật firmware thân máy.
2. Bật máy, giữ Q.MENU, chọn Film đen trắng. Chưa bấm nửa cò/chưa xoay
   vòng mode. Chờ 1 giây, chụp ảnh màn hình chứa dòng M7.
3. Bấm nửa cò (đóng menu) rồi thả, kiểm tra màu đã đổi. Mở lại Film Hook,
   chọn một Film khác, chụp ảnh màn hình chứa dòng M7.
4. Gửi hai ảnh. Nếu lỗi mới, tắt máy và thay lại GF1HOOK.BIN M6.

## Rebuild
```sh
python3 tools/prepare_menu.py --upstream /path/to/original-v1.0.1 --out /tmp/gf1menu
bash tools/test_host.sh /path/to/original-v1.0.1 /tmp/gf1menu
make -C /tmp/gf1menu CROSS=/path/to/am33_2.0-linux-
```
Source hashes and payload placement are checked. No Flash builder target.
