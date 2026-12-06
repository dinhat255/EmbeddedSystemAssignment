# F407: nối chân, chạy thử và đo đạc

Hướng dẫn cho board **STM32F407G-DISC1** chạy firmware `RFID_Attendance_F407`. Có thể chạy bản FreeRTOS (`APP_USE_RTOS = 1`) hoặc bản superloop (`APP_USE_RTOS = 0`). Cả hai dùng chung cách nối chân.

## 1. Linh kiện

| Linh kiện                            | Ghi chú                                                                                                                                     |
| ------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------- |
| STM32F407G-DISC1 và cáp mini-USB     | Cáp cắm vào cổng ST-LINK: cấp nguồn, nạp code, debug                                                                                        |
| Module RC522                         | **Chỉ dùng 3.3 V**                                                                                                                          |
| LCD 1602 hoặc 2004 kèm mạch I2C PCF8574 | Code dùng địa chỉ 0x27 (viết 8 bit là `0x4E` trong `i2c-lcd.c`)                                                                             |
| Buzzer active TMB12A03 (3 V, 2 chân) | Cắm thẳng vào board. Tùy chọn thêm 1 điện trở 100 Ω                                                                                         |
| Mạch USB–UART mức 3.3 V              | CP2102, CH340 hoặc FT232. Nối board với máy tính chạy `Serial-Server`. Hoặc dùng cáp USB→RS232 (DB9) kèm module HW-044 (MAX3232), xem mục 2 |
| Dây cắm cái–cái                      |                                                                                                                                             |

## 2. Nối chân

Board có hai header đực 2×25 chân là **P1** và **P2**. Tên từng chân được in trên board, và chân 1 có đánh dấu riêng. Số thứ tự chân lấy theo bảng _MCU pin description versus board function_ trong tài liệu UM1472 của ST: chân lẻ nằm ở một cột, chân chẵn ở cột bên cạnh, mỗi hàng gồm hai chân.

**Toàn bộ RC522, LCD và buzzer cắm trên header P2**, và gần như dồn hết về đầu header. Chỉ mạch USB–UART cắm sang P1, vì đó là một cáp riêng đi về máy tính.

### Header P2: phần dùng tới

```
 hàng   chân lẻ            chân chẵn
  1   [ 1] GND  LCD      [ 2] GND  RC522
  2   [ 3] 5V   LCD VCC  [ 4] 5V    -
  3   [ 5] 3V   RC522 3.3V [ 6] 3V RC522 RST
  ...
 10   [19] PB8  LCD SCL  [20] PB9  LCD SDA
 11   [21] BOOT0  -      [22] VDD   -
 12   [23] PB6    -      [24] PB7   -
 13   [25] PB4  RC522 MISO [26] PB5 RC522 MOSI
 14   [27] PD7  RC522 SDA  [28] PB3 RC522 SCK
 15   [29] PD5    -      [30] PD6  BUZZER +
  ...
 25   [49] GND  BUZZER −  [50] GND
```

Các ô có dấu `-` là chân không dùng, **để trống**.

### RC522 (7 dây, đều trên P2)

| RC522    | Chân P2   | Tên chân                               |
| -------- | --------- | -------------------------------------- |
| 3.3V     | P2-5      | 3V                                     |
| RST      | P2-6      | 3V. Firmware không điều khiển chân này |
| GND      | P2-2      | GND                                    |
| MISO     | P2-25     | PB4                                    |
| MOSI     | P2-26     | PB5                                    |
| SDA (SS) | P2-27     | PD7                                    |
| SCK      | P2-28     | PB3                                    |
| IRQ      | Không nối |                                        |

**Không cấp 5 V cho RC522.**

### LCD I2C 1602 hoặc 2004 (4 dây, đều trên P2)

| LCD | Chân P2 | Tên chân |
| --- | ------- | -------- |
| GND | P2-1    | GND      |
| VCC | P2-3    | 5V       |
| SCL | P2-19   | PB8      |
| SDA | P2-20   | PB9      |

PB8 và PB9 chịu được 5 V, nên dùng được với điện trở kéo lên 5 V có sẵn trên mạch I2C.

### Buzzer TMB12A03 (P2)

TMB12A03 là buzzer active **3 V**, có 2 chân. Chân **dài hơn**, hoặc chân có in dấu "+", là chân **+**. Cắm thẳng vào board, không cần linh kiện thêm:

| Chân buzzer       | Chân P2 | Tên chân |
| ----------------- | ------- | -------- |
| **+** (chân dài)  | P2-30   | PD6      |
| **−** (chân ngắn) | P2-49   | GND      |

- Firmware đưa PD6 lên mức cao để kêu. Không cần sửa code.
- **Không cấp 5 V cho buzzer này.**
- Buzzer ăn khoảng 25–30 mA ở 3 V, sát giới hạn của một chân GPIO (khuyến nghị dưới 20 mA, tối đa tuyệt đối 25 mA). Với firmware này buzzer chỉ kêu từng tiếng 180 ms (tiếng dài 0,6 s, cả chuỗi 3 tiếng khoảng 0,9 s) nên dùng được.
- Muốn an toàn hơn, mắc thêm **điện trở 100 Ω** nối tiếp giữa P2-30 và chân + của buzzer. Tiếng sẽ nhỏ hơn một chút.

**Tùy chọn, nếu muốn kêu to và không tải chân GPIO:** đệm qua một transistor NPN (S8050, 2N2222 hoặc BC547) cùng một điện trở 1 kΩ.

```
P2-22 (VDD 3V) ──── (+) Buzzer (−) ──── C
                                         │  NPN
P2-30 (PD6) ──── 1 kΩ ──────────────── B
                                         │
P2-49 (GND) ─────────────────────────── E
```

Thứ tự chân C, B, E tùy loại transistor. Ví dụ S8050 và 2N2222 vỏ TO-92, nhìn mặt phẳng có chữ, thường là E-B-C từ trái sang phải; BC547 là C-B-E. Xem datasheet của đúng loại bạn có. Mạch này cũng không cần sửa code.

### USB–UART (3 dây, trên P1)

| Mạch USB–UART | Chân P1        | Tên chân        |
| ------------- | -------------- | --------------- |
| TX            | P1-13          | PA3 (USART2_RX) |
| RX            | P1-14          | PA2 (USART2_TX) |
| GND           | P1-1 hoặc P1-2 | GND             |

Hai chân TX và RX phải **nối chéo**. Không nối chân 5V/3V3 của mạch USB–UART vào board. Tốc độ là **115200** baud.

### Thay thế: cáp USB→RS232 (DB9) và module HW-044 (MAX3232)

Cáp USB→RS232 dùng mức điện áp RS232 (khoảng ±12 V). **Không bao giờ nối thẳng DB9 vào board.** Module HW-044 đổi mức RS232 về mức TTL 3.3 V.

```
Máy tính ── cáp USB→RS232 ──(DB9)── HW-044 ──(4 dây TTL)── P1 của board
```

| Chân TTL của HW-044 | Chân P1        | Tên chân                                          |
| ------------------- | -------------- | ------------------------------------------------- |
| VCC                 | P1-3           | VDD (3 V). **Không dùng 5V**, để mức TTL là 3.3 V |
| GND                 | P1-1 hoặc P1-2 | GND                                               |
| TXD                 | P1-14          | PA2 (USART2_TX)                                   |
| RXD                 | P1-13          | PA3 (USART2_RX)                                   |

- Cách nối trên đã chạy được trên board thật: TXD của HW-044 nối **thẳng** vào PA2 (TX của board), RXD nối vào PA3. Nhãn trên module này ghi theo phía vi điều khiển, nên **không** nối chéo như mạch USB–UART.
- Cắm đầu DB9 của cáp vào đầu DB9 của HW-044.
- Dò chân theo **tên in trên board** (PA2, PA3, GND, VDD), không chỉ đếm số thứ tự.
- Nếu server nhận toàn ký tự lạ, hoặc board đứng ở "Waiting for Serial connect" dù server đã chạy: kiểm tra hai dây có đúng chân PA2/PA3 không, rồi thử đổi chỗ chúng.
- Muốn thử riêng cáp và module: nối tắt chân TXD với RXD trên HW-044. Chữ máy tính gửi đi phải quay về đúng nguyên văn.
- Nếu cáp CH340 báo lỗi "A device attached to the system is not functioning" khi mở cổng COM, cài driver CH340 bản 3.4 (SparkFun, file "Windows (ZIP) — Driver v3.4") bằng **Device Manager > Update driver > Have Disk**.
- Trên máy tính, cổng COM là cổng của cáp USB→RS232 (xem trong Device Manager), tốc độ vẫn là **115200**.

### Có sẵn trên board, không cần nối

| Chức năng                   | Chân                     |
| --------------------------- | ------------------------ |
| Nút đổi chế độ READ/SAVE    | B1, nút xanh dương (PA0) |
| LED xanh lá: chế độ READ    | PD12                     |
| LED cam: đang chờ server    | PD13                     |
| LED đỏ: mất kết nối         | PD14                     |
| LED xanh dương: chế độ SAVE | PD15                     |

## 3. Chuẩn bị phần mềm

1. Mở `RFID_Attendance_F407` trong STM32CubeIDE. Chọn scheduler trong `Core/Inc/app_config.h` (`APP_USE_RTOS`), rồi build cấu hình **Debug**.
2. Cắm mạch USB–UART vào máy tính. Xem số cổng COM trong Device Manager.
3. Chạy server (PowerShell, tại thư mục gốc dự án). Chỉ **lần đầu** mới cần tạo môi trường ảo:

   ```powershell
   cd Serial-Server
   python -m venv .venv
   .\.venv\Scripts\python.exe -m pip install -r requirements.txt
   ```

   Mỗi lần chạy, gõ ba lệnh sau trong **cùng một cửa sổ** PowerShell (biến `$env:` chỉ có hiệu lực trong cửa sổ đã đặt nó):

   ```powershell
   $env:SERIAL_PORT = "COM11"      # đổi thành cổng của bạn
   $env:SERIAL_BAUD = "115200"
   .\.venv\Scripts\python.exe -u main.py
   ```

   Khi server in ra `Serial PORT: COM11` và `Heartbeat started` là đã sẵn sàng. Nếu server cứ báo `retrying`, cổng COM đang bị chương trình khác giữ (server cũ chưa tắt, phần mềm serial monitor): tắt chương trình đó đi.

4. Chạy server xong thì **bấm reset board**. Nếu board đã báo "Serial FAILED", nó không tự kết nối lại khi server chạy lên, phải reset.

## 4. Chạy và xem số đo (Live Expressions)

1. Trong CubeIDE, bấm **Debug**, rồi bấm **Resume** (F8).
2. Mở **Window > Show View > Live Expressions**. Thêm hai biến `g_app_report` và `g_sched_report`, rồi mở rộng để xem từng trường.
3. Firmware cập nhật hai biến này **mỗi 5 giây**. Trường `g_app_report.window` tăng thêm 1 mỗi lần cập nhật. Live Expressions đọc RAM qua SWD trong lúc board đang chạy, nên không cần thêm chân hay dây nào.
4. Để biết RC522 có trả lời qua SPI không, thêm hai biến sau. Firmware chỉ ghi chúng một lần lúc khởi động:

   | Biến                    | Giá trị đúng       | Nếu sai                                                     |
   | ----------------------- | ------------------ | ----------------------------------------------------------- |
   | `g_rc522_version`       | `0x91` hoặc `0x92` | `0x00` hoặc `0xFF`: dây SPI, chân CS (PD7) hoặc nguồn 3.3 V sai |
   | `g_rc522_diag.passed`   | `1`                | `0`: RC522 không ghi/đọc lại được thanh ghi, kiểm tra lại dây  |

   Sau khi Serial OK, `g_app_report.rfid_poll.n` khoảng 50 trong mỗi cửa sổ 5 s (quét mỗi 100 ms).

SWV (SWO) không dùng được với cách nối này, vì PB3 đang làm SCK cho RC522. `printf` trong firmware vẫn còn nhưng sẽ không hiện ra ở đâu cả.

Quy ước âm báo của buzzer: **1 tiếng (180 ms) = thành công, 3 tiếng (180 ms, cách nhau 180 ms) = có vấn đề.** Riêng điểm danh thành công kêu **1 tiếng dài 600 ms** cho dễ nhận ra.

| Sự kiện                                   | LCD                           | Buzzer   |
| ----------------------------------------- | ----------------------------- | -------- |
| Kết nối được server (nhận heartbeat)      | "RFID Mode: READ"             | 1 tiếng  |
| Bấm B1 đổi chế độ READ/SAVE               | "RFID Mode: READ" / "SAVE"    | 1 tiếng  |
| READ: thẻ đã đăng ký                      | Tên / MSSV                    | **1 tiếng dài** |
| SAVE: lưu UID mới                         | "UID Saved: XX XX XX XX"      | 1 tiếng  |
| READ: thẻ chưa đăng ký hoặc chưa điền tên | "Provided UID / Not found!"   | 3 tiếng  |
| SAVE: UID đã có                           | "Provided UID / Already saved!" | 3 tiếng |
| SAVE: server lưu thất bại                 | "Something went / wrong on Save!" | 3 tiếng |
| Mất kết nối server                        | "Serial FAILED"               | 3 tiếng  |

Chuỗi 3 tiếng luôn được kêu hết; nếu có sự kiện mới trong lúc đó, tiếng của sự kiện mới kêu ngay sau (cách 180 ms).

Trình tự khởi động bình thường:

1. LCD hiện từng chữ, căn giữa: "RFID ATTENDANCE" (dòng 1), "GROUP 25" (dòng 2), "Starting..." (dòng 4), sau đó dừng 2 giây.
2. LCD hiện "Waiting for / Serial connect" kèm số đếm ngược 9 → 0, LED cam sáng.
3. Khi nhận được heartbeat: LCD hiện "RFID Mode: READ / Put your card", LED xanh lá sáng, buzzer kêu 1 tiếng.

## 5. Kiểm thử chấp nhận

Chạy lần lượt các bước. Đánh dấu kết quả cho từng bản build.

| ID  | Thao tác                                      | Kết quả đúng                                                                                                             | RTOS | Superloop |
| --- | --------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------ | ---- | --------- |
| T1  | Reset board, **không** chạy server            | Đếm ngược 9→0, sau 10 s LCD hiện "Serial FAILED / Press reset btn!", LED đỏ nhấp nháy khoảng 300 ms, buzzer kêu 3 tiếng   | ☐    | ☐         |
| T2  | Chạy server rồi reset board                   | Vào chế độ READ (như mục 4), LED xanh lá                                                                                 | ☐    | ☐         |
| T3  | Quẹt thẻ đã đăng ký trong `Database/uid.csv`  | LCD hiện tên ở dòng 1 và mã ở dòng 2 trong 3 s, kêu 1 tiếng dài. Server in `<- Received from STM32:  0 XX XX XX XX`     | ☐    | ☐         |
| T4  | Quẹt thẻ chưa đăng ký                         | "Provided UID / Not found!", kêu 3 tiếng                                                                                 | ☐    | ☐         |
| T5  | Quẹt lại đúng thẻ vừa quẹt                    | Không có gì xảy ra, server không nhận thêm dòng nào (lọc thẻ trùng)                                                      | ☐    | ☐         |
| T6  | Sau 3 s kể từ T3/T4                           | LCD tự quay về "RFID Mode: READ"                                                                                         | ☐    | ☐         |
| T7  | Bấm nút B1                                    | "RFID Mode: SAVE", LED xanh dương, kêu 1 tiếng                                                                           | ☐    | ☐         |
| T8  | Bấm B1 hai lần thật nhanh (dưới 0,2 s)        | Chỉ đổi chế độ một lần                                                                                                   | ☐    | ☐         |
| T9  | Ở chế độ SAVE, quẹt thẻ mới                   | "UID Saved: XX XX XX XX", kêu 1 tiếng, `uid.csv` có thêm dòng mới                                                        | ☐    | ☐         |
| T10 | Đổi sang READ rồi lại SAVE, quẹt lại thẻ ở T9 | "Provided UID / Already saved!", kêu 3 tiếng                                                                             | ☐    | ☐         |
| T11 | Đang ở READ thì tắt server (Ctrl+C)           | Sau khoảng 6 s hiện "Serial FAILED", LED đỏ nhấp nháy, kêu 3 tiếng. Bật lại server thì board **không** tự kết nối lại, phải bấm reset | ☐    | ☐         |

## 6. Đo đạc để so sánh hai bản

Với **mỗi** bản build (`APP_USE_RTOS` = 1, rồi = 0):

1. Nạp bản build, mở Live Expressions, chạy server.
2. Để chạy khoảng 60 s. Trong lúc đó quẹt thẻ khoảng 5 lần và bấm nút khoảng 3 lần.
3. Mỗi lần `window` tăng, chụp màn hình hoặc chép giá trị. Lấy **3 lần liên tiếp**.

Ý nghĩa các trường. Mỗi số đo thời gian là một `trace_summary_t` gồm `n` (số lần), `last_us`, `avg_us`, `max_us`, đơn vị micro giây:

| Trường                         | Ý nghĩa                                                                                                                                                                               |
| ------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `g_app_report.resp_lcd`        | Từ lúc nhận xong dòng phản hồi của server đến lúc LCD vẽ xong                                                                                                                         |
| `g_app_report.card_uart`       | Từ lúc đọc được thẻ đến lúc gửi xong UID qua UART                                                                                                                                     |
| `g_app_report.button`          | Từ ngắt nút bấm đến lúc đổi xong chế độ (LED và LCD)                                                                                                                                  |
| `g_app_report.rfid_poll`       | Thời gian một lần `MFRC522_Check()`                                                                                                                                                   |
| `g_sched_report.rfid_late`     | Lần quét thẻ bắt đầu trễ bao nhiêu so với lưới 100 ms (jitter)                                                                                                                        |
| `g_sched_report.cpu_permille`  | Superloop: thời gian CPU bận, 1000 = 100 %                                                                                                                                            |
| `g_sched_report.overruns`      | Superloop: số chu kỳ 10 ms chạy quá giờ                                                                                                                                               |
| `g_sched_report.cycle_late`    | Superloop: chu kỳ bắt đầu trễ bao nhiêu so với lưới 10 ms (độ trôi)                                                                                                                   |
| `g_sched_report.cycle_body`    | Superloop: thời gian chạy một vòng. `max_us` là WCET đo được                                                                                                                          |
| `g_sched_report.task[i]`       | RTOS: lần lượt các task UI, RFID, STAT, IDLE. Gồm `cpu_permille` và `stack_free_min_words` (stack chưa từng dùng tới, đơn vị word = 4 byte). CPU bận = 1000 − `cpu_permille` của IDLE |
| `g_sched_report.heap_free_min` | RTOS: heap còn trống ít nhất từ lúc chạy (byte)                                                                                                                                       |

Bảng tổng hợp cho báo cáo:

| Chỉ số                                | Superloop     | FreeRTOS      |
| ------------------------------------- | ------------- | ------------- |
| Flash (text)                          | 29,812 B      | 40,056 B      |
| RAM (data + bss)                      | 2,872 B       | 15,280 B      |
| CPU bận (%)                           |               |               |
| `resp_lcd` avg / max (µs)             |               |               |
| `card_uart` avg / max (µs)            |               |               |
| `button` max (µs)                     |               |               |
| `rfid_late` max (µs)                  |               |               |
| `cycle_body` max (µs) / overruns      |               | không áp dụng |
| Stack tối thiểu còn trống (UI / RFID) | không áp dụng |               |

## 7. Sự cố thường gặp

| Hiện tượng                                      | Kiểm tra                                                                                                             |
| ----------------------------------------------- | -------------------------------------------------------------------------------------------------------------------- |
| Đứng ở "Waiting for Serial connect" rồi báo lỗi | Cổng COM, tốc độ 115200, đã nối chung GND. Dây TX/RX: mạch USB–UART thì nối **chéo**, HW-044 thì nối **thẳng** (TXD→PA2, RXD→PA3). HW-044 còn dây VCC (VDD) và GND không. Cổng COM không bị chương trình khác giữ. Xong thì chạy server trước, rồi **bấm reset board**: đã báo lỗi thì board không tự kết nối lại |
| Quẹt thẻ không phản ứng                         | Trước hết LCD phải đang ở "RFID Mode: READ/SAVE" (Serial OK), vì firmware chỉ quét thẻ khi Serial đã OK. LED đỏ trên RC522 sáng chỉ có nghĩa là có nguồn, chưa chắc SPI đúng: xem `g_rc522_version` và `g_rc522_diag.passed` (mục 4). Kiểm tra RC522 cấp 3.3 V (P2-5), RST nối 3V (P2-6), 4 dây tín hiệu ở P2-25 đến P2-28 đúng thứ tự. Đưa thẻ sát đầu đọc |
| Quẹt lại cùng một thẻ không thấy gì             | Đúng thiết kế: board bỏ qua thẻ vừa gửi cho tới khi quẹt thẻ khác hoặc bấm B1. Ví dụ vừa điền tên vào `uid.csv`, muốn quẹt lại thẻ cũ thì bấm B1 hai lần trước |
| LCD trắng hoặc toàn ô vuông                     | Chỉnh biến trở độ tương phản, kiểm tra địa chỉ I2C (0x27 hay 0x3F), VCC 5 V (P2-3)                                   |
| Buzzer không kêu                                | Kiểm tra chiều chân: + (chân dài) nối P2-30 (PD6), − nối P2-49 (GND). Nếu dùng transistor, kiểm tra lại thứ tự C-B-E |
| Live Expressions không cập nhật                 | Board phải đang chạy (Resume), chờ quá 5 s cho lần cập nhật đầu tiên                                                 |
| Board treo ngay sau khi bật RTOS                | Bấm Pause, xem call stack có dừng ở `configASSERT` hoặc `vApplicationStackOverflowHook` trong `sched_rtos.c` không   |
