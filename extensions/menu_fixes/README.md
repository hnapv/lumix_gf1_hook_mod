# GF1 Film Hook v1.0.1 — Menu Fix M6 (histogram conflict)

**Hardware-informed menu fix; experimental SD runtime. No flash update.**
The user's Japanese GF1 confirmed M2 stable key input, M5 still flickering,
and most importantly: disabling the stock Histogram eliminates the
right-side menu flicker. M6 returns to the M2 renderer and key handling.
M3/M5 forced bank rotation is deliberately removed.

## What M6 changes
- The native live-view histogram ROM routine at 0x4007838A..0x40078895
  cooperates with three RAM rendering primitives (rectangle, frame,
  bitmap/icon). M6 guards these entry points using their actual native
  return PC in MDR. If the call came from that exact histogram function
  and Film Hook owns the recording display, skip its pixel drawing.
  All unrelated callers execute the exact displaced native instructions.
- Each guard has a fixed native CALL frame and uses RETF with the native
  register list. No nested calls/MDR changes. Four RAM patch signatures
  (the three drawing primitives and original M2 postdraw hook) are all
  checked before installing any; failed verification restores originals.
- Does not write the native Histogram preference, configuration memory,
  exposure, AE, any framebuffer-bank flags, plane-1 registers, or flash.
  Histogram's normal drawing resumes automatically when Film Hook exits.
  The native histogram calculations are not disabled.
- Keeps 63 films and the same input handling and appearance.
  NO FILM says STOCK M6H after at least one Histogram draw was skipped;
  STOCK M6 means no such call yet. Marker is latched/reset on menu exit.
- Verified exact ROM calls and RAM signatures and computer tests, but
  the guard must still be tested on actual GF1 for flicker and restore.

## Install/test (Vietnamese)
1. Tắt GF1. Sao lưu GF1HOOK.BIN đang dùng (giữ cả M2 để phục hồi).
2. Chép GF1HOOK.BIN mới vào gốc SD, giữ GF1LOOKS.BIN.
   Không chép / cập nhật firmware thân máy.
3. Bật máy và **bật lại Histogram gốc**. Kiểm tra biểu đồ vàng hiện
   trong Live View bình thường.
4. Giữ Q.MENU để mở Film Hook, chọn OFF STOCK. Chờ một giây.
   Báo chữ STOCK M6H (guard đã chạy) hoặc STOCK M6. Để menu yên
   và đổi Film liên tục, kiểm tra có hết nhấp nháy không.
5. Bấm MENU/SET thoát, kiểm tra Histogram có hiện lại không.
   Thử mở/đóng 2–3 lần; kiểm tra nút vẫn mượt.
6. Nếu bất thường, tắt máy, thay GF1HOOK.BIN bản M2. Có thể tắt
   Histogram thủ công như giải pháp đã xác nhận trên máy của bạn.

## Rebuild
```sh
python3 tools/prepare_menu.py --upstream /path/to/original-v1.0.1 --out /tmp/gf1menu
bash tools/test_host.sh /path/to/original-v1.0.1 /tmp/gf1menu
make -C /tmp/gf1menu CROSS=/path/to/am33_2.0-linux-
```
Source hashes and payload placement are checked. No Flash builder target.
