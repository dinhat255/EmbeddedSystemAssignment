# Ảnh cho báo cáo

Chụp ngày 06/12/2026 trên STM32F407G-DISC1, bản build FreeRTOS. Ảnh LCD lấy từ video quay board, ảnh terminal lấy từ video quay màn hình của cùng buổi chạy, nên log terminal khớp với từng màn hình LCD.

Quy ước tên:

- `lcd_NN_*.jpg`: chỉ màn hình LCD (đã cắt, phóng to). `lcd_NN_*_board.jpg`: toàn cảnh, thấy được LED trên board.
- `term_NN_*.png`: chỉ phần log terminal. `term_NN_*_screen.png`: cả màn hình (uid.csv phía trên, terminal phía dưới).
- `hw_*`: ảnh phần cứng. `csv_*`: file dữ liệu.

## Phần cứng và dữ liệu

| File | Chú thích gợi ý |
|---|---|
| `hw_01_hardware_overview.jpg` | Toàn cảnh hệ thống: STM32F407G-DISC1, RC522, LCD2004 I2C, buzzer, HW-044 (MAX3232) và cáp USB-RS232 |
| `term_07_uid_csv_named_screen.png` | `uid.csv` sau khi điền tên và MSSV cho thẻ vừa lưu `87 F3 31 25` |
| `csv_01_attendance_list_06-12-2026.png` | File điểm danh trong ngày: lần quẹt cuối và tổng số lần quẹt của từng thẻ |

## Kịch bản chạy (LCD ↔ terminal)

| # | LCD | Terminal | Chú thích gợi ý | LED / buzzer |
|---|---|---|---|---|
| 1 | `lcd_01_boot_screen` | — | Màn hình khởi động | — |
| 2 | `lcd_02_waiting_serial_countdown_8`, `lcd_03_…_2` | — | Chờ heartbeat từ server, đếm ngược 10 s | Cam |
| 3 | `lcd_04_serial_failed_no_server` | — | Không có server sau 10 s → trạng thái ERR | Đỏ nhấp nháy, 3 tiếng |
| 4 | — | `term_01_server_start` | Server mở COM11 và gửi heartbeat `H\|STM32PY` mỗi 2 s | — |
| 5 | `lcd_05_mode_read` | — | Nhận heartbeat → OK, chế độ READ | Xanh lá, 1 tiếng |
| 6 | `lcd_06_read_nguyen_duy_nhat` | `term_02_read_nguyen_duy_nhat` | Thẻ đã đăng ký: hiện tên và MSSV, ghi điểm danh | 1 tiếng dài |
| 7 | `lcd_07_read_vu_quoc_tuan`, `lcd_08_read_pham_tan_tai` | `term_03_read_vu_quoc_tuan_pham_tan_tai` | Hai thành viên còn lại | 1 tiếng dài |
| 8 | `lcd_09_mode_save` | — | Bấm nút B1 → chế độ SAVE | Xanh dương, 1 tiếng |
| 9 | `lcd_10_save_already_saved` | `term_04_save_duplicate_s_dup` | Lưu thẻ đã có (`B3 E3 CB 30`) → `S\|DUP` | 3 tiếng |
| 10 | `lcd_11_read_not_found` | `term_05_read_unknown_r_err` | Về READ, quẹt thẻ chưa đăng ký `87 F3 31 25` → `R\|ERR` | 3 tiếng |
| 11 | `lcd_12_mode_save_again`, `lcd_13_save_uid_saved` | `term_06_save_new_card_s_ok` | SAVE thẻ mới → `S\|OK`, server thêm dòng vào `uid.csv` | 1 tiếng |
| 12 | `lcd_14_read_ngo_ho_quan` | `term_08_read_ngo_ho_quan` | Sau khi điền tên trong `uid.csv`, thẻ mới đọc được ngay | 1 tiếng dài |
| 13 | `lcd_15_serial_failed_heartbeat_lost` | `term_09_server_stopped` | Tắt server → mất heartbeat quá 6 s → ERR, phải reset board | Đỏ nhấp nháy, 3 tiếng |

`lcd_04` và `lcd_15` cùng hiện `Serial FAILED` nhưng khác nguyên nhân: không bao giờ nhận được heartbeat, và mất heartbeat khi đang chạy.

LED đỏ nhấp nháy 300 ms nên trong `lcd_04_…_board.jpg` và `lcd_15_…_board.jpg` LED đang tắt. Hai ảnh `lcd_04_serial_failed_no_server_red_led.jpg` và `lcd_15_serial_failed_heartbeat_lost_red_led.jpg` là khung hình lúc LED đỏ đang sáng (LED ở `lcd_15` bị dây che một phần).

**Ảnh LED phóng to (nên dùng trong báo cáo):**

| File | Nội dung |
|---|---|
| `led_00_all_states.jpg` | 4 trạng thái LED cạnh nhau: cam, xanh lá, xanh dương, đỏ |
| `led_01_orange_pending.jpg` | LED cam phóng to + LCD "Waiting for Serial connect" |
| `led_02_red_error_no_server.jpg` | LED đỏ phóng to + LCD "Serial FAILED" (không có server khi khởi động) |
| `led_03_green_read.jpg` | LED xanh lá phóng to + LCD "RFID Mode: READ" |
| `led_04_blue_save.jpg` | LED xanh dương phóng to + LCD "RFID Mode: SAVE" |
| `led_05_red_error_heartbeat_lost.jpg` | LED đỏ phóng to + LCD "Serial FAILED" (mất heartbeat) |

Ảnh gốc thấy LED nào (bản `_board.jpg` hoặc `_red_led.jpg`):

| LED | Ý nghĩa | Ảnh |
|---|---|---|
| Cam (PD13) | Đang chờ server | `lcd_02_…_board`, `lcd_03_…_board` |
| Đỏ (PD14) | Lỗi kết nối | `lcd_04_…_red_led`, `lcd_15_…_red_led` |
| Xanh lá (PD12) | Chế độ READ | `lcd_05`, `lcd_06`, `lcd_07`, `lcd_08`, `lcd_11`, `lcd_14` (`_board`) |
| Xanh dương (PD15) | Chế độ SAVE | `lcd_09`, `lcd_10`, `lcd_12`, `lcd_13` (`_board`) |

`lcd_01_boot_screen_board.jpg` chưa có LED nào sáng (đang khởi động). Các đèn đỏ ở gần cổng USB, trên RC522 và trên HW-044 là đèn nguồn/ST-LINK, không phải LED trạng thái.

## Chạy test trên PC

| File | Nội dung |
|---|---|
| `test_01_sil_f407_part1.png`, `test_01_sil_f407_part2.png`, `test_01_sil_f407_part3.png` | Test SIL bản F407, in từng check `PASS` đến `86 checks, 0 failures` (ba ảnh nối tiếp) |
| `test_01_sil_summary_both_boards.png` | Dòng tổng của test SIL: F407 86 check, F103 84 check, 0 lỗi |
| `test_02_server_run.png` | Unit test Serial-Server: 13 test, OK |

## Số đo Super-loop vs FreeRTOS (Live Expressions)

| File | Bản | Đọc gì |
|---|---|---|
| `meas_rtos_01_button_rfid_late_cpu.png` | FreeRTOS | CPU bận = 1000 − `task[3].cpu_permille` (IDLE) = 17,7 %; `button` max 17,6 ms; `rfid_late` max 15,2 ms |
| `meas_rtos_02_resp_lcd.png` | FreeRTOS | `resp_lcd` n = 2, avg 12,9 ms, max 13,1 ms |
| `meas_superloop_01_cpu_overruns_cycle.png` | Super-loop | `cpu_permille` 158 (15,8 %), `overruns` 50; `cycle_body` max 15,8 ms; `rfid_late` 0,85 ms |
| `meas_superloop_02_button_cycle_rfid_late.png` | Super-loop | `button` n = 1, 32,4 ms; `resp_lcd` avg 21,4 ms, max 23,3 ms; `cycle_body` max 20,6 ms |
| `meas_superloop_03_resp_lcd.png` | Super-loop | `resp_lcd` n = 1, 22,5 ms |

Mỗi ảnh có thêm bản `_marked.png`: khoanh đỏ các dòng dùng trong bảng so sánh và ghi giá trị đã đổi ra ms / %. Báo cáo dùng bản `_marked`; bản không đuôi là ảnh gốc.

Ảnh super-loop là khung hình cắt từ video quay màn hình (`Recording 2026-12-06 115858.mp4`, `120515.mp4`). Ở bản này Live Expressions đọc RAM chập chờn và hiện 0 ở một số ô, nên mỗi ảnh được chọn sao cho trọn nhóm số cần đọc.

Hai màn hình `Something went / wrong on Save!` (`S|ERR`) và `Wrong message / Format` không tạo được với server thật, vì server không gửi hai phản hồi đó. Chúng được kiểm tra trong test SIL (`tests/f407_sil`, log ở `docs/test_logs/sil_f407.txt`).
