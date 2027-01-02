# GF1 Film Hook v1.0.1 — M8 colour-start refresh test (SD only)

Experimental, not yet validated on camera. Retains M6 key handling and
histogram guards and M7 diagnostic latches.

Real GF1 M7 results: before half-shutter, P1A1L0C0T0H1 and unchanged colour;
after half-shutter, P1A1L1C0T1H1 and correct monochrome. User also confirmed
changing the stock Film Mode via Q.MENU activates the selected monochrome
without half-shutter or mode dial.

M8 requests stock recording configuration submission using the native
argument-free dirty notification (0x4001D5E9) when the active look and
native global tone pointer disagree about binding. The original UI loop
flushes the request after the event. It verifies the entire native function
signature first. No new native code patch sites, direct colour-record
writes, native setting selection changes, or synthetic key events. No
additional request on shutter, movie, playback or mode-change exits.
One request per desired binding transition in a menu session; an explicit
menu confirm/cancel can retry once. No polling, no OSD-thread calls, and no
body flash modifications. An asynchronous native upload may not follow
a dirty request; the camera test determines whether the request suffices.

Title example: `M8 P1A1L0C0T0H1R1`:
- P: colour RAM patch verified.
- A: active recipe pointer.
- L: native trampoline substituted look into global colour record since boot.
- C: substitution into another record since boot.
- T: native global tone pointer currently references the look.
- H: histogram guard hit in this session.
- R: M8 called the stock dirty notification since boot (not proof of refresh).

## Test on Japanese GF1 already running Film Hook 1.0.1
1. Tắt máy, sao lưu GF1HOOK.BIN đang dùng. Chép GF1HOOK.BIN M8 vào gốc
   thẻ SD, giữ nguyên GF1LOOKS.BIN. KHÔNG cập nhật firmware thân máy.
2. Bật máy, giữ Q.MENU, chọn DELTA 400 (46/63), chờ 1–2 giây. Chưa bấm
   nửa cò, chưa xoay vòng mode, chưa thay Film Mode gốc. Kiểm tra màu
   và chụp ảnh dòng M8.
3. Nhấn MENU/SET; kiểm tra màu có đổi không. Mở lại menu và chụp ảnh dòng
   M8 nếu chưa đổi màu. Đổi một Film màu, thử OFF STOCK.
4. Thử A và M; kiểm tra phím, histogram, một ảnh JPEG. Nếu máy bất thường,
   ngừng test, tắt máy và thay lại GF1HOOK.BIN M6/M7 (hoặc bỏ thẻ SD khi tắt).
   Không dùng bản này làm bản duy nhất cho buổi chụp quan trọng.

## Rebuild
```sh
python3 tools/prepare_menu.py --upstream /path/to/original-v1.0.1 --out /tmp/gf1menu
bash tools/test_host.sh /path/to/original-v1.0.1 /tmp/gf1menu
make -C /tmp/gf1menu CROSS=/path/to/am33_2.0-linux-
```
Source hashes and payload placement are checked. No Flash builder target.
