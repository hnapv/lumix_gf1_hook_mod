# GF1 Film Hook v1.0.1 — Menu Fix M4-DIAG (SD runtime)

**Read-only native display diagnostic, not a flicker fix or Auto Exposure
Preview release. No flash update.** The user's Japanese GF1 already runs
Film Hook 1.0.1. On hardware, M2 fixed first-press/double-step problems;
M3 reported STOCK M3F, meaning its checked bank-rotation path fell back
to the M2 presenter, with residual flicker and no noticeable input lag.

M4 uses the M2 menu controller and renderer, not M3 forced rotation.
It preserves native bank selection, draw/submit behavior, and film looks.
It adds read-only snapshots at the verified pre-rotate entry, before
present, and after present. The only added display request is the
original stock refresh flag (asynchronous). Both exact RAM patch
signatures must match. No new native bank flag writes, buffer copies,
MMIO, ISP/sensor writes, or flash writes. Only the OFF header changes.
The three rows freeze after one complete capture, or after four
before/after callbacks if the native rotation entry never runs.

## Install/test (Vietnamese)
1. Tắt GF1. Sao lưu GF1HOOK.BIN đang dùng trên thẻ SD.
2. Chép GF1HOOK.BIN mới vào thư mục gốc thẻ, giữ GF1LOOKS.BIN.
   Không chép firmware body, không chạy Update Firmware.
3. Bật máy, giữ Q.MENU mở Film Hook. Chọn OFF STOCK (NO FILM).
4. Đợi 2–3 giây. Chụp cận cảnh ba dòng M4 R, B, A trong tiêu đề
   (nếu hiện M4 R NONE vẫn gửi ảnh). Nếu chỉ ghi M4 WAIT, chuyển sang
   một cuộn khác rồi quay lại OFF STOCK. Không cần clip hoặc file log.
5. Nếu máy có biểu hiện bất thường, tắt máy, thay lại GF1HOOK.BIN
   từ bản M2 đã hoạt động. Không cập nhật firmware body.

## Rebuild
```sh
python3 tools/prepare_menu.py --upstream /path/to/original-v1.0.1 --out /tmp/gf1menu
bash tools/test_host.sh /path/to/original-v1.0.1 /tmp/gf1menu
make -C /tmp/gf1menu CROSS=/path/to/am33_2.0-linux-
```
The preparation script checks exact upstream source hashes, creates a new
directory and never copies the flash loader/builder. ELF and payload
are validated against existing SD-loader limits. See docs/analysis.md.
