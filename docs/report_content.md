# Hệ thống điểm danh RFID trên STM32F407

> Môn CO3053 – Hệ thống nhúng, HCMUT · **Nhóm 25**
> Nguyễn Duy Nhất (2312462) · Vũ Quốc Tuấn (2313772) · Phạm Tấn Tài (2313012) · Ngô Hồ Quân (2312832)

---

## 1. Giới thiệu

### 1.1 Bài toán

Điểm danh thủ công tốn thời gian và dễ bị điểm danh hộ. Nhóm xây dựng một **thiết bị điểm danh bằng thẻ RFID**: sinh viên quẹt thẻ, thiết bị hiển thị tên và MSSV, phát âm báo, và máy tính ghi lại thời điểm điểm danh trong ngày.

### 1.2 Mục tiêu

| # | Mục tiêu |
|---|---|
| G1 | Đọc UID thẻ MIFARE 13,56 MHz bằng RC522, phản hồi cho người dùng bằng LCD, LED và buzzer |
| G2 | Hai chế độ: **READ** (điểm danh) và **SAVE** (đăng ký thẻ mới), đổi bằng nút bấm |
| G3 | Giao tiếp với máy chủ Python qua UART theo một giao thức văn bản tự định nghĩa, có heartbeat để phát hiện mất kết nối |
| G4 | Firmware đáp ứng thời gian thực mềm; so sánh hai kiến trúc phần mềm: **super-loop có ngắt** và **FreeRTOS**, dùng chung một lớp ứng dụng |
| G5 | Kiểm thử có hệ thống: test SIL firmware và unit test server trên máy tính, kiểm thử trên phần cứng thật |

### 1.3 Đặc điểm của hệ thống

- Đây là một **hệ thống nhúng**: bộ xử lý gắn trong một thiết bị có chức năng cố định, tương tác trực tiếp với người dùng và môi trường qua cảm biến (đầu đọc RFID, nút bấm) và cơ cấu chấp hành (LCD, LED, buzzer).
- Thiết bị kết nối với máy chủ qua cáp nối tiếp; dữ liệu điểm danh được thu thập tập trung và phân tích bằng notebook thống kê. Đây là mô hình thu thập dữ liệu kiểu **IoT** ở quy mô nhỏ, và là bước đầu để chuyển sang kết nối không dây.
- Tập CSV và các biểu đồ thống kê đóng vai trò một **digital shadow** của lớp học: dữ liệu đi một chiều từ thế giới thật (lượt quẹt thẻ) sang dữ liệu số. Phản hồi tên và MSSV về LCD chỉ để thông báo, không điều khiển quá trình vật lý nào, nên hệ thống chưa phải digital twin.

| Yêu cầu của hệ nhúng | Thể hiện trong hệ thống |
|---|---|
| Thời gian thực | Phản hồi quẹt thẻ, nút bấm, phát hiện mất kết nối đều có deadline (mục 3.6) |
| Tin cậy | Heartbeat và timeout, trạng thái lỗi rõ ràng, phát hiện tràn stack và hết heap, hàng đợi có chính sách khi đầy |
| Tiết kiệm tài nguyên | Flash ~30–40 KB, RAM ~3–15 KB trên MCU 1 MB / 192 KB; CPU ngủ bằng `WFI` khi rảnh |

---

## 2. Kiến trúc tổng thể

### 2.1 Sơ đồ khối

```mermaid
flowchart LR
    subgraph Board["STM32F407G-DISC1 (Cortex-M4F, 72 MHz)"]
        APP["Firmware<br/>app.c + scheduler"]
    end
    CARD(("Thẻ MIFARE")) -. "RF 13,56 MHz" .-> RC522["RC522<br/>đầu đọc RFID"]
    RC522 <-- "SPI1 562,5 kHz" --> APP
    APP -- "I2C1 100 kHz" --> LCD["LCD 20x4<br/>HD44780 + PCF8574"]
    APP -- "GPIO PD6" --> BUZ["Buzzer active"]
    APP -- "GPIO PD12..15" --> LED["4 LED trạng thái"]
    BTN["Nút B1 (PA0)"] -- "EXTI0" --> APP
    APP <-- "USART2 115200 8N1<br/>mức TTL 3,3 V" --> HW044["HW-044<br/>MAX3232"]
    HW044 <-- "RS232 ±12 V" --> USB["Cáp USB–RS232<br/>(CH340)"]
    USB <-- "USB / COM11" --> PC["PC: Serial-Server (Python)"]
    PC <--> DB[("uid.csv<br/>attendance_lists/*.csv")]
    DB --> NB["stats.ipynb<br/>biểu đồ thống kê"]
```

Hình minh họa: `docs/report_images/hw_01_hardware_overview.jpg` (hệ thống thực tế).

### 2.2 Phân chia trách nhiệm

| Thành phần | Vai trò | Lý do |
|---|---|---|
| Firmware STM32 | Đọc thẻ, giao diện người dùng (LCD, LED, buzzer), quản lý chế độ, giám sát kết nối | Phần cần đáp ứng tức thời, tiêu thụ ít, chạy độc lập |
| Serial-Server (Python) | Tra cứu và ghi CSV, ghi log điểm danh, gửi heartbeat | Thao tác file và dữ liệu dễ làm trên PC; MCU không cần hệ thống file |
| CSV và notebook | Lưu trữ và phân tích | Dễ mở bằng Excel, dễ thống kê bằng pandas |

Phần có ràng buộc thời gian chạy trên MCU; phần xử lý dữ liệu chạy trên máy tính có hệ điều hành đầy đủ. Hai bên chỉ trao đổi qua một kênh truyền thông với giao thức rõ ràng, nên có thể thay đổi một bên mà không ảnh hưởng bên kia.

### 2.3 Giao thức UART

Mỗi thông điệp là **một dòng văn bản kết thúc bằng `\n`**.

| Chiều | Khung | Ý nghĩa |
|---|---|---|
| PC → MCU | `H\|STM32PY` | Heartbeat, mỗi 2 s |
| MCU → PC | `0 AA BB CC DD` | READ: tra cứu thẻ |
| MCU → PC | `1 AA BB CC DD` | SAVE: đăng ký thẻ |
| PC → MCU | `R\|Tên-MSSV` / `R\|ERR` | Kết quả READ: tìm thấy / không thấy |
| PC → MCU | `S\|OK` / `S\|DUP` / `S\|ERR` | Kết quả SAVE: đã lưu / đã tồn tại / lỗi |

Giao thức dạng văn bản để dễ theo dõi bằng terminal; mã lệnh 1 ký tự cùng dấu `|` giúp firmware phân loại thông điệp bằng một phép so sánh. Firmware giới hạn mỗi dòng 32 byte; dòng dài hơn bị cắt, không gây tràn bộ đệm.

---

## 3. Phần cứng, máy trạng thái và điều phối

### 3.1 Phần cứng

| Linh kiện | Giao tiếp | Chân MCU | Ghi chú |
|---|---|---|---|
| STM32F407G-DISC1 | – | – | Cortex-M4F, 1 MB Flash, 192 KB SRAM, ST-LINK/V2 tích hợp (SWD) |
| RC522 (MFRC522) | SPI1 | SCK PB3, MISO PB4, MOSI PB5, CS PD7 | Chỉ dùng 3,3 V; SPI hạ xuống 562,5 kHz cho dây cắm dài |
| LCD 2004 + PCF8574 | I2C1 | SCL PB8, SDA PB9 | Địa chỉ 0x27; PB8, PB9 chịu được 5 V |
| Buzzer active TMB12A03 | GPIO | PD6 | 3 V, ~25–30 mA |
| Nút B1 | EXTI0 | PA0 | Có sẵn trên board |
| 4 LED | GPIO | PD12 xanh lá (READ), PD13 cam (chờ), PD14 đỏ (lỗi), PD15 xanh dương (SAVE) | Có sẵn trên board; ảnh: `docs/report_images/led_00_all_states.jpg` |
| HW-044 (MAX3232) + cáp USB–RS232 CH340 | USART2 | TX PA2, RX PA3 | Chuyển mức RS232 ±12 V ↔ TTL 3,3 V |

**Xung nhịp:** HSE 8 MHz → PLL (M = 4, N = 72, P = 2) → SYSCLK 72 MHz; APB1 = APB2 = 36 MHz. TIM2 chạy 1 MHz làm đồng hồ micro giây để đo thời gian.

### 3.2 Các lựa chọn thiết kế phần cứng

| Vấn đề | Lựa chọn |
|---|---|
| **Ba loại bus nối tiếp** | Mỗi bus dùng đúng thế mạnh: SPI (nhanh, song công, chân chọn chip riêng) cho RC522; I2C (2 dây, có địa chỉ) cho LCD; UART (điểm–điểm, không cần clock chung) cho PC |
| **Đồng bộ và bất đồng bộ** | SPI và I2C có clock chung; UART bất đồng bộ nên hai bên phải thống nhất tốc độ 115200 và khung 8N1 |
| **Master/slave** | MCU là master trên SPI và I2C; RC522 và PCF8574 là slave, chỉ trả lời khi được gọi |
| **Thanh ghi ngoại vi và `volatile`** | Ngoại vi (TIM2, GPIO) truy cập qua địa chỉ bộ nhớ; biến dùng chung với ngắt khai báo `volatile` |
| **Ưu tiên ngắt (NVIC)** | UART ưu tiên 6, nút bấm ưu tiên 7: mất byte UART là mất dữ liệu, còn nút bấm chờ thêm vài µs không sao. Dùng 4 bit ưu tiên, không dùng sub-priority |
| **Mức điện áp** | RS232 dùng ±12 V, không được nối thẳng vào MCU nên phải qua MAX3232. Linh kiện 3,3 V (RC522, buzzer) không cấp 5 V |
| **Dòng tải GPIO** | Buzzer ~25–30 mA, sát giới hạn một chân GPIO; có thể mắc nối tiếp điện trở 100 Ω hoặc đệm qua transistor NPN |
| **Tiết kiệm năng lượng** | CPU vào sleep mode bằng `WFI` khi không có việc: trong idle hook của FreeRTOS và trong vòng chờ của super-loop |
| **Chọn nền tảng** | Dùng MCU Cortex-M thay vì máy tính nhúng chạy Linux: rẻ, tiêu thụ ít, thời gian đáp ứng xác định; phần cần hệ điều hành đầy đủ đặt trên PC |

### 3.3 Máy trạng thái

Ứng dụng là một **máy trạng thái hữu hạn mở rộng**: trạng thái chính là trạng thái kết nối, kèm biến trạng thái phụ `rfid_mode` (READ/SAVE) và các biến thời gian. Đây là **máy Mealy**: hành động (vẽ LCD, kêu buzzer, gửi UART) gắn với chuyển trạng thái và sự kiện, không chỉ với trạng thái.

```mermaid
stateDiagram-v2
    [*] --> PENDING : app_start() / LED cam, "Waiting for Serial connect"
    PENDING --> OK : H|STM32PY / LED theo chế độ, 1 tiếng
    PENDING --> ERR : [chờ ≥ 10 s] / LED đỏ, "Serial FAILED", 3 tiếng
    OK --> ERR : [không có heartbeat > 6 s] / LED đỏ, 3 tiếng
    ERR --> [*] : nút RESET (khởi động lại)

    state OK {
        [*] --> READ
        READ --> SAVE : nút B1 [cách lần trước ≥ 200 ms] / LED xanh dương, 1 tiếng
        SAVE --> READ : nút B1 [≥ 200 ms] / LED xanh lá, 1 tiếng
    }
```

**Bảng chuyển trạng thái:**

| Trạng thái \ Sự kiện | `H\|STM32PY` | `R\|…` / `S\|…` | Thẻ | Nút B1 | Tick (10 ms) |
|---|---|---|---|---|---|
| **PENDING** | → OK | bỏ qua | không quét | bỏ qua | đếm ngược; ≥ 10 s → ERR |
| **OK / READ** | cập nhật thời điểm heartbeat | hiện kết quả 3 s rồi quay lại | gửi `0 UID` (lọc thẻ trùng) | → SAVE | > 6 s không heartbeat → ERR |
| **OK / SAVE** | như trên | như trên | gửi `1 UID` | → READ | như trên |
| **ERR** | bỏ qua | bỏ qua | không quét | bỏ qua | nhấp nháy LED đỏ 300 ms |

Mọi cặp trạng thái–sự kiện đều có hành vi xác định, nên máy trạng thái **đầy đủ** (không thiếu chuyển trạng thái) và **tất định** (mỗi cặp chỉ có một kết quả). ERR là trạng thái kết thúc có chủ đích: buộc người vận hành kiểm tra kết nối rồi reset, tránh việc thiết bị âm thầm chạy khi server có vấn đề.

**Cài đặt:** dùng `switch-case` theo trạng thái trong `app_tick()` và `handle_line()` của `app.c`. Các hàm `enter_pending()`, `enter_ok()`, `enter_error()` gom **hành động khi vào trạng thái** (entry action) vào một chỗ.

**Lọc thẻ trùng:** thẻ vừa gửi được nhớ trong `sent_uid`; quẹt lại cùng thẻ bị bỏ qua cho đến khi quẹt thẻ khác hoặc đổi chế độ. Nhờ vậy giữ thẻ trên đầu đọc không làm gửi lặp mỗi 100 ms.

### 3.4 Điều phối: hai kiến trúc

Lớp ứng dụng (`app.c`) không phụ thuộc vào cách điều phối. Chọn kiến trúc bằng hằng `APP_USE_RTOS` trong `app_config.h`:

| | `APP_USE_RTOS = 0` | `APP_USE_RTOS = 1` |
|---|---|---|
| Kiến trúc | **Round-robin có ngắt** và hàng đợi sự kiện | **RTOS có preemption** (FreeRTOS V11.1.0) |
| File | `sched_superloop.c` | `sched_rtos.c` |

**Nguyên tắc chung:** trình phục vụ ngắt (ISR) chỉ ghi nhận sự kiện và đẩy vào hàng đợi; việc xử lý sự kiện nằm ngoài ngắt. ISR nhờ vậy rất ngắn và không chặn các ngắt khác.

#### a) Super-loop có ngắt

Mỗi 10 ms, vòng lặp chạy 3 bước rồi ngủ `WFI` đến slot kế tiếp:

1. Lấy hết sự kiện trong hàng đợi (dòng UART, nút bấm) và xử lý.
2. Nếu đến lượt (mỗi 100 ms) thì quét RC522.
3. Gọi `app_tick()`: timeout, buzzer, LED.

Lưới thời gian dựa trên **timer phần cứng** TIM2, không dựa vào số vòng lặp, nên không bị trôi khi thời gian chạy mỗi vòng thay đổi. Nếu một vòng chạy quá 10 ms (**overrun**), vòng lặp bỏ qua các slot đã lỡ thay vì chạy dồn, và đếm số lần overrun.

#### b) FreeRTOS

| Task | Ưu tiên | Kích hoạt | Việc |
|---|---|---|---|
| UI | 3 | có sự kiện, hoặc mỗi 10 ms | toàn bộ logic ứng dụng, LCD, LED, buzzer, gửi UART |
| RFID | 2 | mỗi 100 ms (`vTaskDelayUntil`) | `MFRC522_Check()`, đẩy sự kiện thẻ vào hàng đợi |
| STAT | 1 | mỗi 5 s | tổng hợp số đo |
| Idle | 0 | khi rảnh | `WFI` |

- **Ưu tiên cố định theo Rate-Monotonic:** chu kỳ càng ngắn thì ưu tiên càng cao (UI 10 ms > RFID 100 ms > STAT 5 s).
- **Preemption:** khi server trả lời, ISR UART đẩy sự kiện và UI task (ưu tiên 3) chiếm CPU ngay, kể cả khi RFID task đang quét.
- **`vTaskDelayUntil`** (thay vì `vTaskDelay`) để chu kỳ quét 100 ms không bị trôi theo thời gian thực thi.
- **Giao tiếp bằng queue:** `xQueueSendFromISR` và `portYIELD_FROM_ISR`. Các ISR gọi API FreeRTOS có mức ưu tiên số ≥ 5 (`configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY`).
- **Không có đảo ngược ưu tiên (priority inversion):** chỉ UI task dùng LCD, UART TX, LED và buzzer, nên không có tài nguyên dùng chung giữa các task và không cần mutex. Các task chỉ trao đổi qua hàng đợi.
- **Bộ nhớ:** `heap_4`, heap kernel 12 KB; `configCHECK_FOR_STACK_OVERFLOW = 2`; khi tràn stack hoặc hết heap, hook tắt ngắt và dừng hệ thống.

```mermaid
flowchart TB
    subgraph ISR["Mức ngắt (ngắn, không chặn)"]
        U["USART2 RX ISR<br/>ghép từng byte thành dòng"]
        B["EXTI0 ISR<br/>ghi nhận nút bấm"]
    end
    Q[["Hàng đợi sự kiện (8 phần tử)"]]
    U -- "APP_EV_LINE" --> Q
    B -- "APP_EV_BUTTON" --> Q
    R["RFID task / slot 100 ms<br/>MFRC522_Check()"] -- "APP_EV_CARD<br/>(RTOS: qua queue;<br/>super-loop: gọi thẳng)" --> A
    Q --> A["app_handle_event()<br/>FSM, LCD, buzzer, UART TX"]
    T["Tick 10 ms"] --> K["app_tick()<br/>timeout, buzzer, LED"]
```

### 3.5 Dữ liệu dùng chung giữa ngắt và chương trình chính

| Kỹ thuật | Cài đặt |
|---|---|
| **Vùng găng có lưu/khôi phục trạng thái ngắt** | `sched_post_from_isr()` (super-loop): `primask = __get_PRIMASK(); __disable_irq(); … __set_PRIMASK(primask);`. Cần thiết vì ISR UART (ưu tiên 6) có thể ngắt ISR nút bấm (ưu tiên 7) trong khi cả hai cùng ghi hàng đợi. Khôi phục PRIMASK cũ thay vì gọi `__enable_irq()`, để không vô tình bật lại ngắt khi hàm được gọi lúc ngắt đang tắt |
| **Ring buffer một bên ghi, một bên đọc** | Chỉ phía ngắt tăng `head`, chỉ vòng lặp tăng `tail`; ghi dữ liệu xong mới cập nhật chỉ số; phía đọc dùng `__DMB()` trước khi trả slot |
| **Chính sách khi hàng đợi đầy** | Bỏ sự kiện mới và **đếm** vào `queue_dropped`; giá trị này nằm trong số liệu đo |
| **Biến đọc/ghi nguyên tử** | `scanning_enabled` là `volatile uint8_t`, một nơi ghi, một nơi đọc, không cần khóa |
| **Biến `volatile`** | Chỉ số hàng đợi và các biến chẩn đoán đọc qua SWD (`g_rc522_version`, …) |

### 3.6 Yêu cầu thời gian thực

Một ràng buộc thời gian là **hard** nếu lỡ deadline có thể gây hậu quả nghiêm trọng. Hệ điểm danh không có ràng buộc nào như vậy, nên tất cả là **soft real-time**. Dù vậy, nhóm vẫn xác định deadline và kiểm tra trường hợp xấu nhất cho từng yêu cầu.

| ID | Yêu cầu | Deadline | Loại | Cơ chế đáp ứng |
|---|---|---|---|---|
| R1 | Quét thẻ đều đặn | chu kỳ 100 ms | Soft | Slot 100 ms theo TIM2 / `vTaskDelayUntil` |
| R2 | Phản hồi người dùng sau khi quẹt thẻ (LCD + buzzer) | ≤ 1 s | Soft | Sự kiện + preemption (RTOS) |
| R3 | Phản hồi nút bấm | ≤ 100 ms | Soft | EXTI + hàng đợi; chống dội 200 ms |
| R4 | Phát hiện mất server | ≤ 6 s + 10 ms | Soft | Timeout heartbeat trong `app_tick()` |
| R5 | Không mất byte UART | trước byte kế tiếp (~87 µs ở 115200) | Chặt nhất | Nhận trong ISR, ưu tiên ngắt cao nhất của ứng dụng |
| R6 | Âm báo đúng nhịp | 180 ms / 600 ms ± 10 ms | Soft | Buzzer không chặn, cập nhật mỗi 10 ms |

R5 có deadline dưới 100 µs, quá ngắn để xử lý trong vòng lặp hay trong task, nên việc nhận từng byte phải nằm trong ISR.

**Ước lượng thời gian xấu nhất cho R2:**

| Bước | Thời gian |
|---|---|
| Chờ đến lượt quét | ≤ 100 ms |
| `MFRC522_Check()` | ~15,8 ms (đo) |
| Gửi `0 UID\n` (14 byte ở 115200) | ~1,2 ms |
| Server đọc CSV và trả lời | vài chục ms (phụ thuộc PC, chưa đo) |
| Nhận phản hồi đến lúc LCD vẽ xong | 13,1 ms (RTOS) / 23,3 ms (super-loop) (đo) |
| **Tổng** | ~150–200 ms, nhỏ hơn nhiều so với 1 s |

---

## 4. Các chức năng

| Chức năng | Mô tả | Hình |
|---|---|---|
| Khởi động | Màn hình "RFID ATTENDANCE / GROUP 25 / Starting..." | `docs/report_images/lcd_01_boot_screen.jpg` |
| Chờ kết nối | Đếm ngược 10 s, LED cam | `docs/report_images/lcd_02_waiting_serial_countdown_8.jpg`, `docs/report_images/lcd_03_waiting_serial_countdown_2.jpg`, `docs/report_images/led_01_orange_pending.jpg` |
| Lỗi kết nối khi khởi động | Hết 10 s không có heartbeat | `docs/report_images/lcd_04_serial_failed_no_server.jpg`, `docs/report_images/led_02_red_error_no_server.jpg` |
| Điểm danh (READ) | Hiện tên và MSSV 3 s, 1 tiếng dài 600 ms, server ghi log trong ngày | `docs/report_images/lcd_06_read_nguyen_duy_nhat.jpg`, `docs/report_images/lcd_07_read_vu_quoc_tuan.jpg`, `docs/report_images/lcd_08_read_pham_tan_tai.jpg`, `docs/report_images/term_02_read_nguyen_duy_nhat.png`, `docs/report_images/term_03_read_vu_quoc_tuan_pham_tan_tai.png`, `docs/report_images/csv_01_attendance_list_06-12-2026.png` |
| Thẻ chưa đăng ký | "Provided UID / Not found!", 3 tiếng | `docs/report_images/lcd_11_read_not_found.jpg`, `docs/report_images/term_05_read_unknown_r_err.png` |
| Đổi chế độ | Nút B1 đổi READ ↔ SAVE, LED xanh lá ↔ xanh dương | `docs/report_images/lcd_05_mode_read.jpg`, `docs/report_images/lcd_09_mode_save.jpg`, `docs/report_images/led_03_green_read.jpg`, `docs/report_images/led_04_blue_save.jpg` |
| Đăng ký thẻ (SAVE) | Server thêm UID vào `uid.csv`, LCD hiện UID | `docs/report_images/lcd_13_save_uid_saved.jpg`, `docs/report_images/term_06_save_new_card_s_ok.png`, `docs/report_images/term_07_uid_csv_named_screen.png`, `docs/report_images/lcd_12_mode_save_again.jpg` |
| Thẻ đã tồn tại | "Already saved!", 3 tiếng | `docs/report_images/lcd_10_save_already_saved.jpg`, `docs/report_images/term_04_save_duplicate_s_dup.png` |
| Thẻ mới dùng được ngay | Điền tên và MSSV vào CSV, quẹt lại là điểm danh được, không cần khởi động lại server | `docs/report_images/lcd_14_read_ngo_ho_quan.jpg`, `docs/report_images/term_08_read_ngo_ho_quan.png` |
| Phát hiện mất server | Tắt server, sau 6 s báo lỗi, LED đỏ nhấp nháy | `docs/report_images/lcd_15_serial_failed_heartbeat_lost.jpg`, `docs/report_images/term_09_server_stopped.png`, `docs/report_images/led_05_red_error_heartbeat_lost.jpg` |
| Lọc thẻ trùng | Giữ hoặc quẹt lại cùng thẻ không gửi lặp | – |
| Thống kê | Biểu đồ lượt quẹt theo người, tháng, năm, khung giờ | `statistics/outputs/reads_by_user.png`, `statistics/outputs/reads_by_month_2026.png`, `statistics/outputs/reads_by_year_2026.png`, `statistics/outputs/reads_by_time.png` |

**Quy ước LED:** cam = đang chờ server, xanh lá = chế độ READ, xanh dương = chế độ SAVE, đỏ nhấp nháy = lỗi kết nối. Ảnh tổng hợp 4 trạng thái LED: `docs/report_images/led_00_all_states.jpg`. Các ảnh `led_01`–`led_05` ghép LED phóng to với màn hình LCD cùng thời điểm.

Mỗi ảnh LCD có thêm bản toàn cảnh cùng tên, đuôi `_board.jpg` (ví dụ `docs/report_images/lcd_06_read_nguyen_duy_nhat_board.jpg`). Mỗi ảnh terminal có thêm bản cả màn hình, đuôi `_screen.png`, gồm `uid.csv` ở trên và terminal ở dưới (ví dụ `docs/report_images/term_02_read_nguyen_duy_nhat_screen.png`).

**Quy ước âm báo:**

| Âm báo | Ý nghĩa |
|---|---|
| 1 tiếng ngắn 180 ms | Thao tác thành công (kết nối, đổi chế độ, lưu thẻ) |
| 1 tiếng dài 600 ms | Điểm danh thành công, dễ phân biệt với các thao tác khác |
| 3 tiếng 180 ms | Có vấn đề (không tìm thấy, trùng, lỗi lưu, mất kết nối) |

Buzzer chạy **không chặn**: mỗi mẫu âm là một dãy thời lượng bật/tắt, `buzzer_update()` được gọi mỗi tick. Chuỗi cảnh báo 3 tiếng luôn phát hết rồi mới phát âm báo tiếp theo, nên một lần bấm nút không cắt ngang cảnh báo.

### Sơ đồ tuần tự: một lần điểm danh

```mermaid
sequenceDiagram
    actor SV as Sinh viên
    participant RC as RC522
    participant FW as STM32 (RFID task → UI task)
    participant SV2 as Serial-Server
    participant DB as CSV

    loop mỗi 2 s
        SV2-->>FW: H|STM32PY
    end
    SV->>RC: Đưa thẻ
    FW->>RC: REQA, anticollision (SPI)
    RC-->>FW: UID 13 CE 84 31
    FW->>SV2: "0 13 CE 84 31\n"
    SV2->>DB: tra uid.csv
    DB-->>SV2: Nguyen Duy Nhat, 2312462
    SV2->>DB: ghi attendance_lists/06-12-2026.csv
    SV2-->>FW: R|Nguyen Duy Nhat-2312462
    FW->>FW: LCD 2 dòng, buzzer 600 ms
    Note over FW: sau 3 s LCD quay lại "RFID Mode: READ"
```

---

## 5. Phần mềm

### 5.1 Cấu trúc firmware

```mermaid
flowchart TB
    APP["Lớp ứng dụng: app.c (FSM, giao thức), lcd_util.c, buzzer_util.c"]
    SCH["Lớp điều phối: sched_superloop.c  |  sched_rtos.c + FreeRTOS"]
    DRV["Driver: MFRC522.c, i2c-lcd.c, trace.c"]
    PORT["Board adapter: mfrc522_port.h, main.c (board_buzzer_write…)"]
    HAL["STM32 HAL / CMSIS"]
    HW["Phần cứng"]
    APP --> SCH --> DRV --> PORT --> HAL --> HW
```

- **Tách ứng dụng khỏi phần cứng:** `app.c` chỉ gọi các hàm của board adapter. Nhờ vậy cùng một `app.c` được biên dịch cho F407, cho bản F103 mô phỏng trên Wokwi, và cho test SIL trên PC.
- **Driver RC522 do nhóm viết** theo datasheet NXP MFRC522 và chuẩn ISO/IEC 14443-3: REQA → ATQA → anticollision cascade level 1 → kiểm tra BCC → HLTA. Khi khởi động, firmware đọc thanh ghi version nhiều lần và kiểm tra giá trị ổn định để phát hiện lỗi dây SPI; kết quả đọc được qua SWD.
- **Driver LCD** dựa trên ví dụ của ControllersTech (có ghi nguồn trong README). Nhóm sửa `lcd_clear()` để dùng lệnh clear của HD44780 và mở rộng địa chỉ cho dòng 3–4 của LCD 20×4 (0x94, 0xD4).

### 5.2 Ứng dụng máy chủ (Serial-Server, Python)

- `pyserial` mở cổng COM. Một luồng riêng gửi `H|STM32PY` mỗi 2 s; `threading.Lock` bảo vệ việc ghi cổng giữa hai luồng.
- Mỗi yêu cầu đều đọc lại `uid.csv`, nên sửa CSV có hiệu lực ngay, không cần khởi động lại server.
- File điểm danh theo ngày `attendance_lists/dd-mm-yyyy.csv` (ngày theo giờ địa phương, giờ ghi dạng 24 giờ) lưu `last_log_date` và `total_reads` của từng thẻ (`docs/report_images/csv_01_attendance_list_06-12-2026.png`).
- Tự phục hồi: mất cổng COM thì thử lại mỗi 2 s; dòng nhiễu (ví dụ khi board reset) bị bỏ qua; CSV sai header thì tự sửa.
- `statistics/stats.ipynb` dùng pandas và matplotlib, xuất 4 biểu đồ.

### 5.3 Công cụ phát triển

| Công cụ | Cách dùng |
|---|---|
| **Biên dịch chéo** | Viết code trên PC, biên dịch bằng `arm-none-eabi-gcc` trong STM32CubeIDE, nạp qua ST-LINK |
| **Gỡ lỗi trên chip (SWD)** | STM32CubeIDE + ST-LINK; **Live Expressions** đọc `g_app_report`, `g_sched_report` trong lúc board đang chạy, không cần dừng CPU. Không dùng được SWV vì chân PB3 (SWO) đang làm SCK cho RC522 |
| **Quản lý phiên bản** | Git, phát triển trên nhánh riêng (`feat/f407-demo-polish`) rồi mới gộp vào `main` |
| **Kiểm thử trên PC** | gcc (MinGW) biên dịch test SIL, script Python `run_sil.py` chạy và báo kết quả; `unittest` của Python cho Serial-Server |
| **Thư viện bên thứ ba** | FreeRTOS (giấy phép MIT), STM32 HAL, driver LCD ControllersTech (ghi nguồn trong README) |

### 5.4 Tài nguyên bộ nhớ

GCC 9.3.1, `-O0`:

| Bản build | Flash (text) | RAM (data + bss) |
|---|---|---|
| Super-loop | 29.812 B (2,8 % của 1 MB) | 2.872 B (1,5 % của 192 KB) |
| FreeRTOS | 40.056 B (3,8 %) | 15.280 B (8 %), trong đó 12 KB là heap kernel |

FreeRTOS tốn thêm ~10 KB Flash và ~12 KB RAM. Đổi lại có ưu tiên thật, preemption, chu kỳ không trôi, và đo được CPU cũng như stack còn trống của từng task.

---

## 6. Kiểm thử

### 6.1 Chiến lược kiểm thử (V-Model)

Mỗi bước thiết kế ở vế trái có một hoạt động kiểm thử tương ứng ở vế phải:

| Vế thiết kế | Vế kiểm thử | Trong dự án |
|---|---|---|
| Yêu cầu (mục 1.2, 3.6) | Kiểm thử chấp nhận | Các test case trên board (mục 6.4): người dùng thao tác trên board thật với thẻ thật và server thật |
| Kiến trúc (FSM, giao thức UART, scheduler) | Kiểm thử tích hợp | Board ↔ server qua UART, đối chiếu LCD với log terminal (T2–T4, T9–T12); đo thời gian trên board (mục 6.6) |
| Module (`app.c`, `buzzer_util.c`, `lcd_util.c`; `csv_util.py`, `attendance_lists_util.py`) | Unit test | Test SIL firmware (mục 6.2) và unit test server (mục 6.3), chạy trên PC |

Kiểm thử được chia thành hai nơi chạy: **trên máy tính** (firmware biên dịch bằng gcc, server chạy bằng Python, phần cứng được giả lập) và **trên board thật** (nạp qua ST-LINK, đọc số đo qua SWD).

| Mức | Nội dung |
|---|---|
| **SIL** (software-in-the-loop) | Code thật của firmware và server chạy trên PC; HAL, LCD, RC522, cổng COM được giả lập (mục 6.2, 6.3) |
| **Kiểm thử trên board thật** | Board, RC522, thẻ, LCD, buzzer và server đều thật (mục 6.4); đo thời gian bằng TIM2 và Live Expressions (mục 6.6) |

Nhóm không dùng MIL, PIL và HIL. Các mức này cần khi hệ thống thật đắt, nguy hiểm hoặc chưa có để thử. Ở đây nhóm có sẵn board, đầu đọc RFID, thẻ và server, nên kiểm thử trực tiếp trên hệ thống thật.

### 6.2 Test SIL của firmware

**Cách chạy:** `python tests/f407_sil/run_sil.py --board f407` (bản F103: `--board f103`); script in ra từng check đạt (`PASS: …`) rồi dòng tổng. Script biên dịch **đúng các file** `app.c`, `buzzer_util.c`, `lcd_util.c` của từng board bằng gcc với `-Wall -Wextra`; HAL, LCD, UART và RC522 được giả lập; thời gian do test điều khiển.

**Cách một check hoạt động:** test gọi trực tiếp các hàm của `app.c` như firmware thật vẫn gọi: đưa vào một dòng UART, một lần quẹt thẻ, một lần bấm nút, hoặc cho thời gian trôi từng tick 10 ms. Sau đó test đọc lại nội dung LCD, trạng thái LED, buzzer và chuỗi gửi qua UART từ phần cứng giả lập, rồi so với kết quả mong đợi. Ví dụ, đoạn kiểm timeout heartbeat 6 s trong `tests/f407_sil/test_app.c`:

```c
heartbeat();                     /* server gửi "H|STM32PY" */
uint32_t hb = now;
tick_until(hb + 6000);           /* cho thời gian trôi đúng 6 s, mỗi lần 10 ms */
check(row(0, "RFID Mode: READ"), "no error at exactly 6 s");
tick_until(hb + 6010);           /* thêm một tick 10 ms */
check(row(0, "Serial FAILED") && row(1, "Press reset btn!"), "error after 6 s without heartbeat");
check(LED(SERIAL_ERR_LED_PIN) && !LED(RFID_READ_LED_PIN), "red LED on error");
```

`check()` in `PASS: <tên>` nếu điều kiện đúng, `FAIL: <tên>` kèm nội dung LCD, UART, LED nếu sai. Cuối cùng chương trình in tổng số check và số check sai.

**Kết quả** (06/12/2026): bản F407 đạt **86/86 check**, bản F103 đạt **84/84 check**, không có check nào sai.

- `docs/report_images/test_01_sil_f407_part1.png`, `docs/report_images/test_01_sil_f407_part2.png`, `docs/report_images/test_01_sil_f407_part3.png`: lần chạy bản F407, in từng check `PASS` đến dòng tổng `86 checks, 0 failures` (ba ảnh nối tiếp nhau).
- `docs/report_images/test_01_sil_summary_both_boards.png`: dòng tổng của cả hai bản, F407 `86 checks, 0 failures` và F103 `84 checks, 0 failures`.
- Log đầy đủ: `docs/test_logs/sil_f407.txt`, `docs/test_logs/sil_f103.txt`.

**Các check kiểm những gì:**

| Nhóm | F407 | F103 | Nội dung kiểm tra |
|---|---|---|---|
| Chờ server khi khởi động | 6 | 6 | LCD hiện "Waiting for / Serial connect 9", LED cam, đếm ngược mỗi giây; chưa quét thẻ; bỏ qua nút bấm và dòng không phải heartbeat |
| Nhận heartbeat | 5 | 5 | Vào chế độ READ, LCD "RFID Mode: READ", LED xanh lá, kêu 1 tiếng 180 ms |
| Quẹt thẻ ở READ | 2 | 2 | Gửi đúng `0 11 22 33 44\n` lên server; quẹt lại cùng thẻ thì không gửi lặp |
| Phản hồi của server | 7 | 7 | `R\|tên-MSSV` hiện trên 2 dòng và kêu; giữ 3 s rồi tự về màn hình READ; `R\|ERR` → "Not found!"; `R\|` thiếu dấu `-` → "Wrong message"; mã lạ bị bỏ qua |
| Nút đổi chế độ và SAVE | 7 | 8 | Nút chuyển READ ↔ SAVE và đổi LED; bấm lại trong 200 ms bị bỏ qua; ở SAVE gửi `1 UID`; `S\|OK` hiện UID đã lưu, `S\|DUP` "Already saved!", `S\|ERR` "Something went wrong". F103 có thêm 1 check vì bản này khoá nút 500 ms |
| Dòng UART quá dài | 1 | 1 | Dòng dài hơn bộ đệm bị cắt ở 31 ký tự, không tràn |
| Mất heartbeat | 6 | 6 | Đúng 6 s chưa báo lỗi, quá 6 s thì "Serial FAILED"; LED đỏ nhấp nháy 300 ms; ở trạng thái lỗi bỏ qua mọi heartbeat, phản hồi, nút và thẻ |
| Không có server khi khởi động | 2 | 2 | Đếm về 0, đủ 10 s thì "Serial FAILED" |
| LCD 20×4 | 3 | – | Màn hình khởi động căn giữa trên dòng 0, 1, 3; tên dài 20 ký tự hiện đủ; dòng 2–3 trống sau phản hồi |
| Âm báo buzzer | 47 | 47 | Thời lượng từng tiếng: 1 tiếng dài 600 ms, 1 tiếng ngắn 180 ms, 3 tiếng 180 ms cách 180 ms. Đúng nhịp cả khi tick đến trễ, khi bộ đếm thời gian 32 bit tràn, và khi bấm nút giữa chuỗi cảnh báo (cảnh báo phát hết rồi mới tới tiếng nút) |
| **Tổng** | **86** | **84** | |

LCD giả lập có đúng kích thước của từng board: F407 dùng 20×4, F103 dùng 16×2.

**Độ phủ chuyển trạng thái:** mỗi ô ghi tên check trong log (bản F407):

| Trạng thái \ Sự kiện | `H\|STM32PY` | `R\|…` / `S\|…` / dòng khác | Thẻ | Nút B1 | Tick |
|---|---|---|---|---|---|
| **PENDING** | `OK shows READ mode`, `green LED in READ` | `non-heartbeat ignored while pending` | `no card polling while pending` | `button ignored while pending` | `countdown 8 after 1 s`, `countdown reaches 0`, `error after 10 s without heartbeat` |
| **OK / READ** | `message kept for 3 s`, `no error at exactly 6 s` | `R\|name-id shown on two lines`, `R\|ERR`, `R\| without dash`, `unknown code ignored`, `mode message back after 3 s` | `READ card sent with newline`, `same card not sent twice` | `button -> SAVE`, `second press within 200 ms ignored` | `error after 6 s without heartbeat`, `red LED on error` |
| **OK / SAVE** | chưa có check riêng (cùng nhánh code với READ) | `S\|OK shows scanned UID`, `S\|DUP`, `S\|ERR` | `same card sent again after mode change, SAVE prefix` | `button back to READ after debounce` | chưa có check riêng (cùng nhánh code với READ) |
| **ERR** | `error state is final until reset` | `error state is final until reset` | `no card polling in error` | `error state is final until reset` | `red LED blinks every 300 ms` |

Mọi chuyển trạng thái trong sơ đồ mục 3.3 (PENDING→OK, PENDING→ERR, OK→ERR, READ→SAVE, SAVE→READ) đều có check. Hai ô của OK/SAVE chưa có check riêng.

**Các test case kiểm bằng SIL** (cần đo thời gian chính xác hoặc khó thao tác trên board):

| ID | Nội dung | Check trong log |
|---|---|---|
| T5 | Quẹt lại cùng thẻ không gửi lặp; đổi chế độ thì gửi lại | `same card not sent twice`, `same card sent again after mode change, SAVE prefix` |
| T6 | Sau khi hiện kết quả, LCD giữ đúng 3 s rồi tự về "RFID Mode: READ" | `message kept for 3 s`, `mode message back after 3 s` |
| T8 | Bấm B1 hai lần trong 200 ms chỉ đổi chế độ 1 lần | `second press within 200 ms ignored` |
| – | `S\|ERR` và "Wrong message" (server thật không gửi hai phản hồi này) | `S\|ERR`, `R\| without dash` |

**Giới hạn:** driver `i2c-lcd.c`, `MFRC522.c` và hai scheduler không nằm trong SIL. Các phần này chỉ được kiểm trên board (mục 6.4, 6.6).

### 6.3 Unit test của Serial-Server

**Cách chạy:** `Serial-Server/.venv/Scripts/python.exe -m unittest discover -s tests/server -v`. Test gọi code thật của `csv_util.py`, `attendance_lists_util.py` và hàm `handle_line()` trong `main.py`. Test dùng một thư mục `Database` tạm, một cổng serial giả ghi lại phản hồi gửi về STM32, và một đồng hồ giả để đặt ngày giờ.

**Cách một test hoạt động:** mỗi test tạo dữ liệu ban đầu (`uid.csv` có sẵn vài thẻ), đặt đồng hồ giả, gọi hàm của server như khi nhận một dòng từ STM32, rồi kiểm tra phản hồi gửi về và nội dung file CSV. Ví dụ, test kiểm giờ ghi theo dạng 24 giờ trong `tests/server/test_server.py`:

```python
def test_log_time_uses_24_hour_clock(self):
    self.set_now(local_epoch(2026, 12, 6, 14, 5))          # đồng hồ giả: 14:05
    self.call(CSV.read_db, "13 CE 84 31")                   # STM32 gửi "0 13 CE 84 31"
    self.assertEqual(self.attendance("06-12-2026")["last_log_date"].tolist(),
                     ["06.12.2026 14:05"])                  # file điểm danh phải ghi 14:05
```

**Các tình huống được kiểm:**

| Test | Kiểm tra |
|---|---|
| `test_read_registered_card_replies_name_and_logs` | Thẻ đã đăng ký → `R\|Nguyen Duy Nhat-2312462`, file điểm danh có 1 dòng, `total_reads = 1` |
| `test_second_read_increments_total_reads` | Quẹt lần 2 → `total_reads = 2`, cập nhật giờ |
| `test_read_unknown_card_replies_err_and_logs_nothing` | Thẻ lạ → `R\|ERR`, không ghi điểm danh |
| `test_read_card_without_name_replies_err` | Thẻ đã SAVE nhưng chưa điền tên → `R\|ERR` |
| `test_save_new_card_replies_ok_and_appends_row` | SAVE thẻ mới → `S\|OK`, `uid.csv` thêm dòng |
| `test_save_existing_card_replies_dup_without_new_row` | SAVE thẻ đã có → `S\|DUP`, không thêm dòng |
| `test_name_filled_after_save_is_used_without_restart` | Điền tên vào `uid.csv` → quẹt lại được ngay |
| `test_missing_uid_csv_is_recreated`, `test_broken_header_is_repaired` | `uid.csv` mất hoặc sai header → tự tạo lại / sửa |
| `test_noise_lines_are_ignored` | Dòng nhiễu (`HB`, `garbage`, `0`, ký tự lỗi) không gọi tra cứu |
| `test_log_time_uses_24_hour_clock` | Quẹt lúc 14:05 → ghi `14:05` |
| `test_attendance_file_uses_local_date` | Quẹt lúc 06:30 ngày 07/12 (giờ Việt Nam) → ghi vào `07-12-2026.csv` |
| `test_new_file_after_midnight` | Server chạy qua 0h → lượt quẹt sau 0h vào file ngày mới |

**Kết quả:** ảnh `docs/report_images/test_02_server_run.png` cho thấy cả **13/13 test đạt** (`Ran 13 tests`, `OK`). Log: `docs/test_logs/server_tests.txt`.

### 6.4 Kiểm thử trên board thật

Chạy ngày 06/12/2026 với board, thẻ và server thật. Minh chứng là ảnh LCD, ảnh LED và log terminal của buổi chạy. Các mốc thời gian chính xác (10 s, 6 s, 3 s) và nhịp buzzer được kiểm bằng SIL (mục 6.2), vì trên board chỉ quan sát được bằng mắt và tai.

**Cách làm:**

1. Nạp bản build FreeRTOS lên board bằng STM32CubeIDE qua ST-LINK.
2. Nối HW-044 với cáp USB–RS232 vào PC (cổng COM11), chạy Serial-Server với `SERIAL_PORT=COM11`, `SERIAL_BAUD=115200`.
3. Thực hiện lần lượt các thao tác trong bảng dưới. Mỗi bước quan sát LCD, LED và nghe buzzer trên board, đồng thời đối chiếu dòng gửi/nhận trong terminal của server.
4. Quay video board và quay màn hình PC trong suốt buổi chạy; ảnh minh chứng được cắt từ hai video này.

| ID | Thao tác | Kết quả mong đợi | Kết quả | Minh chứng |
|---|---|---|---|---|
| T1 | Reset board, không chạy server | Đếm 9→0, sau 10 s "Serial FAILED", LED đỏ nhấp nháy, 3 tiếng | Đạt. Mốc 10 s kiểm bằng SIL (`error after 10 s without heartbeat`) | `docs/report_images/lcd_02_waiting_serial_countdown_8.jpg`, `docs/report_images/lcd_03_waiting_serial_countdown_2.jpg`, `docs/report_images/lcd_04_serial_failed_no_server.jpg`, `docs/report_images/led_02_red_error_no_server.jpg` |
| T2 | Chạy server rồi reset | Vào READ, LED xanh lá, 1 tiếng | Đạt | `docs/report_images/term_01_server_start.png`, `docs/report_images/lcd_05_mode_read.jpg`, `docs/report_images/led_03_green_read.jpg` |
| T3 | Quẹt thẻ đã đăng ký | Tên và MSSV, 1 tiếng dài, server ghi log | Đạt | `docs/report_images/lcd_06_read_nguyen_duy_nhat.jpg`, `docs/report_images/lcd_07_read_vu_quoc_tuan.jpg`, `docs/report_images/lcd_08_read_pham_tan_tai.jpg`, `docs/report_images/term_02_read_nguyen_duy_nhat.png`, `docs/report_images/term_03_read_vu_quoc_tuan_pham_tan_tai.png`, `docs/report_images/csv_01_attendance_list_06-12-2026.png` |
| T4 | Quẹt thẻ chưa đăng ký | "Not found!", 3 tiếng | Đạt | `docs/report_images/lcd_11_read_not_found.jpg`, `docs/report_images/term_05_read_unknown_r_err.png` |
| T7 | Bấm B1 | SAVE, LED xanh dương, 1 tiếng | Đạt | `docs/report_images/lcd_09_mode_save.jpg`, `docs/report_images/led_04_blue_save.jpg` |
| T9 | SAVE thẻ mới | "UID Saved", `uid.csv` thêm dòng, 1 tiếng | Đạt | `docs/report_images/lcd_12_mode_save_again.jpg`, `docs/report_images/lcd_13_save_uid_saved.jpg`, `docs/report_images/term_06_save_new_card_s_ok.png` |
| T10 | SAVE lại thẻ đã có | "Already saved!", 3 tiếng | Đạt | `docs/report_images/lcd_10_save_already_saved.jpg`, `docs/report_images/term_04_save_duplicate_s_dup.png` |
| T11 | Tắt server khi đang READ | "Serial FAILED", LED đỏ, 3 tiếng; phải reset để chạy lại | Đạt. Mốc 6 s được kiểm bằng SIL (`no error at exactly 6 s`, `error after 6 s without heartbeat`) | `docs/report_images/lcd_15_serial_failed_heartbeat_lost.jpg`, `docs/report_images/term_09_server_stopped.png`, `docs/report_images/led_05_red_error_heartbeat_lost.jpg` |
| T12 | Điền tên cho thẻ vừa SAVE, quẹt lại | Hiện tên ngay, không khởi động lại server, ghi điểm danh | Đạt | `docs/report_images/term_07_uid_csv_named_screen.png`, `docs/report_images/lcd_14_read_ngo_ho_quan.jpg`, `docs/report_images/term_08_read_ngo_ho_quan.png`, `docs/report_images/csv_01_attendance_list_06-12-2026.png` (dòng `87 F3 31 25`) |

T5, T6 và T8 được kiểm bằng SIL (mục 6.2).

### 6.5 Truy vết yêu cầu → thiết kế → kiểm thử

| Yêu cầu | Thiết kế / code | Kiểm thử và minh chứng |
|---|---|---|
| G1 đọc thẻ, phản hồi | `MFRC522_Check`, `lcd_util.c`, `buzzer_util.c` | T3, T4; SIL `R\|name-id shown on two lines`, nhịp buzzer |
| G2 hai chế độ | `handle_button`, `rfid_mode` | T7, T9, T10; SIL `button -> SAVE`, `button back to READ after debounce`, T8 |
| G3 giao thức và heartbeat | `handle_line`, `HEARTBEAT_TIMEOUT_MS`; server `csv_util.py` | T1, T2, T6, T11, T12; SIL heartbeat và timeout; unit test server (mục 6.3) |
| G4 so sánh hai kiến trúc | `sched_superloop.c`, `sched_rtos.c` | Đo trên board, mục 6.6 |
| G5 kiểm thử có hệ thống | `tests/f407_sil`, `tests/server` | SIL 86/84 check, server 13 test, T1–T12 |
| R1 chu kỳ quét 100 ms | slot TIM2 / `vTaskDelayUntil` | `rfid_late` max 15,2 ms (RTOS), 0,85 ms (super-loop), n = 50 mỗi 5 s |
| R2 phản hồi quẹt thẻ ≤ 1 s | hàng đợi sự kiện, UI task ưu tiên cao | `resp_lcd` max 13,1 ms (RTOS), 23,3 ms (super-loop); ước lượng xấu nhất ~150–200 ms (mục 3.6) |
| R3 nút ≤ 100 ms | EXTI0 → hàng đợi | `button` max 17,6 ms (RTOS), 32,4 ms (super-loop); SIL chống dội |
| R4 phát hiện mất server ≤ 6 s + 10 ms | timeout trong `app_tick()` | SIL `no error at exactly 6 s`, `error after 6 s without heartbeat`; T1, T11 |
| R5 không mất byte UART | nhận trong ISR, ưu tiên 6 | **Gián tiếp:** trong T2–T4, T9–T12, mọi dòng server gửi (log terminal) đều hiện đúng trên LCD, không lần nào ra "Wrong message"; SIL kiểm ghép dòng và tràn bộ đệm. Firmware chưa đếm lỗi UART nên chưa có số liệu trực tiếp |
| R6 âm báo đúng nhịp | `buzzer_util.c`, cập nhật mỗi 10 ms | SIL: 1 tiếng dài 600 ms, 1 tiếng ngắn 180 ms, 3 tiếng 180 ms cách 180 ms, đúng nhịp cả khi tick đến trễ |
| Lọc thẻ trùng | `sent_uid` | T5 (SIL) |
| Thẻ mới dùng được ngay | server đọc lại `uid.csv` mỗi lần | T12; unit test `test_name_filled_after_save_is_used_without_restart` |

### 6.6 So sánh Super-loop và FreeRTOS

**Cách đo:** firmware tự đo bằng TIM2 (1 MHz) và cứ 5 s ghi kết quả vào hai biến `g_app_report`, `g_sched_report`. Nhóm đọc hai biến này bằng Live Expressions của STM32CubeIDE qua ST-LINK trong lúc board chạy. Mỗi bản chạy với server thật; trong các khoảng đo, nhóm quẹt thẻ và bấm nút B1, rồi lấy giá trị lớn nhất qua nhiều khoảng. Ngày đo 06/12/2026, build GCC `-O0`.

| Chỉ số | Super-loop | FreeRTOS |
|---|---|---|
| Flash (text) | 29.812 B | 40.056 B |
| RAM (data + bss) | 2.872 B | 15.280 B |
| CPU bận | 15,8 – 17,2 % | 16,3 – 17,7 % |
| Phản hồi LCD sau khi server trả lời (`resp_lcd`) avg / max | ~21,3 / **23,3 ms** | 12,9 / **13,1 ms** |
| Phản hồi nút bấm (`button`) max | **32,4 ms** | **17,6 ms** |
| Trễ lần quét thẻ so với lịch 100 ms (`rfid_late`) max | 0,85 ms | 15,2 ms (khi có bấm nút), ~4 µs khi rảnh |
| Chu kỳ dài nhất (`cycle_body` max) / overrun | 20,6 ms / 50–53 lần mỗi 5 s | không áp dụng |
| Số mẫu (n) trong các ảnh đo | `button` 1; `resp_lcd` 1 mỗi khoảng; `rfid_late` 50; `cycle_body` 441–450 | `button` 5; `resp_lcd` 2; `rfid_late` 50 |

Hình minh họa: `docs/report_images/meas_rtos_01_button_rfid_late_cpu_marked.png`, `docs/report_images/meas_rtos_02_resp_lcd_marked.png` (FreeRTOS); `docs/report_images/meas_superloop_01_cpu_overruns_cycle_marked.png`, `docs/report_images/meas_superloop_02_button_cycle_rfid_late_marked.png`, `docs/report_images/meas_superloop_03_resp_lcd_marked.png` (super-loop).

**Nhận xét:**

- **CPU bận ~16–17 % ở cả hai bản**, chủ yếu do quét thẻ: mỗi lần `MFRC522_Check()` mất ~15,8 ms khi không có thẻ, 10 lần mỗi giây. Chi phí của kernel FreeRTOS không đáng kể so với con số này.
- **Super-loop overrun 50–53 lần mỗi 5 s, đúng bằng số lần quét thẻ (50):** chu kỳ nào có quét thẻ cũng dài hơn slot 10 ms. Cơ chế bỏ slot đã lỡ giữ được lưới thời gian (`rfid_late` ổn định 0,85 ms), nhưng sự kiện đến trong lúc quét phải chờ quét xong. Vì vậy phản hồi nút và phản hồi LCD **chậm hơn ~10–15 ms** so với RTOS: một tác vụ dài làm chậm mọi việc xếp sau nó.
- **FreeRTOS:** UI task (ưu tiên 3) **chen ngang** RFID task (ưu tiên 2) đang quét, nên nút bấm và phản hồi server được xử lý ngay; thời gian còn lại chủ yếu là vẽ LCD qua I2C (~13–17 ms). Đổi lại, RFID task phải chờ khi UI vẽ LCD: `rfid_late` lên 15,2 ms khi bấm nút. Đây là đánh đổi của ưu tiên cố định: task ưu tiên thấp chịu trễ để task quan trọng hơn phản hồi nhanh.
- **Cả hai đều đạt yêu cầu** R1–R3 với biên rộng (32,4 ms so với 100 ms; 23,3 ms so với 1 s). Với deadline cỡ 100 ms loại soft, super-loop là đủ và tiết kiệm ~10 KB Flash, ~12 KB RAM. FreeRTOS dễ mở rộng hơn khi thêm chức năng (ghi dữ liệu vào thẻ, kết nối mạng, màn hình đồ họa).
- **Độ tin cậy của phép so sánh:** số lần bấm nút và phản hồi server trong mỗi khoảng đo ít (1–5 lần), nên chênh lệch `button`, `resp_lcd` giữa hai bản chỉ là kết quả ban đầu. Nguyên nhân của chênh lệch (sự kiện ở super-loop phải chờ lần quét thẻ ~15,8 ms) khớp với số đo `cycle_body` có hàng trăm mẫu.

---

## 7. Độ tin cậy, hạn chế và hướng phát triển

### 7.1 Các cơ chế đảm bảo độ tin cậy

| Rủi ro | Cơ chế | Minh chứng |
|---|---|---|
| Server tắt, cáp lỏng | Heartbeat 2 s, timeout 6 s → ERR | T11; SIL `no error at exactly 6 s`, `error after 6 s without heartbeat` |
| Server chưa chạy khi bật board | Chờ 10 s có đếm ngược rồi báo lỗi | T1; SIL `error after 10 s without heartbeat` |
| Dòng UART quá dài | Cắt ở 31 ký tự, không tràn bộ đệm | SIL `full buffer -> one 31-char line` |
| Lỗi khung, nhiễu UART | `HAL_UART_ErrorCallback` bỏ byte lỗi, tiếp tục nhận | Chưa kiểm thử riêng; firmware chưa đếm số byte lỗi |
| Hàng đợi đầy | Bỏ sự kiện mới và đếm `dropped` | Chưa tạo được tình huống đầy; bản RTOS đo `dropped = 0` trong các khoảng đo (`docs/report_images/meas_rtos_01_button_rfid_late_cpu_marked.png`, `docs/report_images/meas_rtos_02_resp_lcd_marked.png`) |
| Tràn stack, hết heap (RTOS) | `configCHECK_FOR_STACK_OVERFLOW = 2`; hook tắt ngắt và dừng hệ thống | Hook chưa được kích hoạt thử. Số đo trong cùng hai ảnh: `heap_free_min` = 6.368 B trên heap 12.288 B; IDLE `stack_free_min_words` = 106 |
| Dội phím | Chống dội 200 ms bằng phần mềm | SIL `second press within 200 ms ignored` |
| Dây SPI dài | Hạ SPI xuống 562,5 kHz; kiểm tra RC522 khi khởi động | Đọc thẻ đúng trong mọi lần quẹt của T3–T12; kết quả kiểm tra RC522 lúc khởi động chưa được chụp lại |
| `uid.csv` mất hoặc sai header (server) | Tự tạo lại / sửa header | Unit test `test_missing_uid_csv_is_recreated`, `test_broken_header_is_repaired` |
| Dòng nhiễu khi board reset (server) | Bỏ qua dòng sai định dạng | Unit test `test_noise_lines_are_ignored` |

### 7.2 Hạn chế

- Chưa có **watchdog (IWDG)**: nếu firmware treo, thiết bị không tự khởi động lại.
- Trạng thái ERR chỉ thoát được bằng reset (có chủ đích, nhưng bất tiện).
- Chỉ dùng UID thẻ MIFARE để nhận dạng, mà UID có thể bị sao chép, nên chưa đủ an toàn cho môi trường thật.
- Thiết bị phụ thuộc PC qua cáp; chưa lưu được dữ liệu khi mất kết nối.
- Chưa có phân tích tĩnh theo MISRA C và chưa có CI tự động chạy test.
- Test SIL giả lập HAL, LCD và RC522, nên driver `i2c-lcd.c`, `MFRC522.c` và hai scheduler chỉ được kiểm trên board. Cơ chế hàng đợi đầy, lỗi khung UART và hook tràn stack chưa được kích hoạt thử (mục 7.1).

### 7.3 Hướng phát triển

- Thêm IWDG; tự kết nối lại khi heartbeat quay về.
- Xác thực sector của thẻ MIFARE thay vì chỉ đọc UID.
- Thay cáp bằng Wi-Fi hoặc BLE (ví dụ ESP32, MQTT), thêm dashboard web theo dõi điểm danh theo thời gian thực.
- Dùng chế độ tiết kiệm năng lượng sâu hơn (Stop mode, đánh thức bằng ngắt) nếu chạy pin.
- Chạy test SIL và phân tích tĩnh tự động mỗi lần đẩy code lên.

---

## 8. Kết luận

- Hệ thống hoạt động đầy đủ trên phần cứng thật: đọc thẻ, điểm danh, đăng ký thẻ, phát hiện mất kết nối, thống kê.
- Dự án áp dụng các nội dung chính của môn học:
  - giao tiếp phần cứng qua SPI, I2C, UART và ưu tiên ngắt;
  - máy trạng thái và bảng chuyển trạng thái;
  - super-loop có ngắt, hàng đợi sự kiện, vùng găng;
  - RTOS với ưu tiên Rate-Monotonic, preemption, giao tiếp bằng queue, tránh đảo ngược ưu tiên;
  - phân loại ràng buộc thời gian thực và kiểm tra trường hợp xấu nhất;
  - quy trình V-Model, kiểm thử SIL và trên phần cứng, gỡ lỗi qua SWD, quản lý phiên bản bằng Git.
- Cùng một lớp ứng dụng chạy dưới hai scheduler, nên nhóm so sánh được hai kiến trúc bằng số đo thật.

---

## 9. Phân công công việc

| Thành viên | MSSV | Công việc | Mức đóng góp |
|---|---|---|---|
| Nguyễn Duy Nhất | 2312462 | [nhóm điền] | [..] % |
| Vũ Quốc Tuấn | 2313772 | [nhóm điền] | [..] % |
| Phạm Tấn Tài | 2313012 | [nhóm điền] | [..] % |
| Ngô Hồ Quân | 2312832 | [nhóm điền] | [..] % |

Mã nguồn / video demo: [nhóm điền link]

## 10. Tài liệu tham khảo

1. P. Marwedel, *Embedded System Design*, 4th ed., Springer, 2021.
2. STMicroelectronics, *RM0090 – STM32F405/415, STM32F407/417, STM32F427/437 and STM32F429/439 reference manual*.
3. STMicroelectronics, *UM1472 – Discovery kit with STM32F407VG MCU*.
4. NXP, *MFRC522 – Standard performance MIFARE and NTAG frontend*, datasheet.
5. ISO/IEC 14443-3, *Identification cards – Contactless proximity cards – Part 3: Initialization and anticollision*.
6. Hitachi, *HD44780U (LCD-II)*, datasheet; NXP, *PCF8574 remote 8-bit I/O expander*, datasheet.
7. Texas Instruments, *MAX3232 3-V to 5.5-V multichannel RS-232 line driver/receiver*, datasheet.
8. FreeRTOS Kernel V11.1.0 documentation, freertos.org.
9. ControllersTech, ví dụ giao tiếp LCD I2C (HD44780 + PCF8574) với STM32 HAL, controllerstech.com.
10. pySerial documentation, pyserial.readthedocs.io.

---

## Phụ lục A. Gợi ý chia 15 slide thuyết trình

| Slide | Nội dung | Mục | Hình |
|---|---|---|---|
| 1 | Tiêu đề, nhóm 25, thành viên | – | `docs/report_images/hw_01_hardware_overview.jpg` |
| 2 | Bài toán, mục tiêu G1–G5 | 1.1, 1.2 | – |
| 3 | Đặc điểm hệ nhúng, IoT, digital shadow | 1.3 | – |
| 4 | Kiến trúc tổng thể | 2.1, 2.2 | sơ đồ khối |
| 5 | Giao thức UART | 2.3 | bảng khung tin |
| 6 | Phần cứng, chân, bus | 3.1, 3.2 | `docs/report_images/hw_01_hardware_overview.jpg` |
| 7 | Máy trạng thái và bảng chuyển trạng thái | 3.3 | sơ đồ trạng thái |
| 8 | Hai kiến trúc điều phối, bảng task | 3.4 | sơ đồ ISR → hàng đợi |
| 9 | Dữ liệu dùng chung, vùng găng | 3.5 | code `sched_post_from_isr` |
| 10 | Yêu cầu thời gian thực, thời gian xấu nhất | 3.6 | bảng R1–R6 |
| 11 | Chức năng và quy ước LCD/LED/buzzer | 4 | `docs/report_images/lcd_06_read_nguyen_duy_nhat.jpg`, `docs/report_images/lcd_10_save_already_saved.jpg`, `docs/report_images/lcd_11_read_not_found.jpg`, `docs/report_images/lcd_15_serial_failed_heartbeat_lost.jpg`, `docs/report_images/led_00_all_states.jpg` |
| 12 | Sơ đồ tuần tự một lần điểm danh | 4 | sơ đồ tuần tự, `docs/report_images/term_02_read_nguyen_duy_nhat.png` |
| 13 | Cấu trúc firmware, server Python, công cụ | 5 | sơ đồ phân lớp |
| 14 | Kiểm thử: V-Model, SIL, unit test server, kiểm thử trên board, truy vết | 6.1–6.5 | bảng T1–T12, bảng độ phủ chuyển trạng thái |
| 15 | So sánh super-loop và RTOS, hạn chế, hướng phát triển | 6.6, 7, 8 | bảng đo, `docs/report_images/meas_rtos_01_button_rfid_late_cpu_marked.png`, `docs/report_images/meas_rtos_02_resp_lcd_marked.png`, `docs/report_images/meas_superloop_01_cpu_overruns_cycle_marked.png`, `docs/report_images/meas_superloop_02_button_cycle_rfid_late_marked.png`, `docs/report_images/meas_superloop_03_resp_lcd_marked.png` |

## Phụ lục B. Đoạn code tiêu biểu

Các đoạn dưới đây được rút gọn (bỏ phần đo thời gian và kiểm tra lỗi khởi tạo), logic giữ nguyên.

**Vùng găng có lưu/khôi phục trạng thái ngắt** (`sched_superloop.c`):

```c
void sched_post_from_isr(const app_event_t *event)
{
	uint32_t primask = __get_PRIMASK();
	__disable_irq();
	uint8_t head = queue_head;
	uint8_t next = (uint8_t) ((head + 1U) % QUEUE_LENGTH);
	if (next == queue_tail) {
		queue_dropped++;          /* hàng đợi đầy: bỏ và đếm */
	} else {
		queue[head] = *event;
		queue_head = next;        /* cập nhật chỉ số sau cùng */
	}
	__set_PRIMASK(primask);
}
```

**ISR → queue → task trong FreeRTOS** (`sched_rtos.c`):

```c
void sched_post_from_isr(const app_event_t *event)
{
	BaseType_t woken = pdFALSE;
	if (xQueueSendFromISR(event_queue, event, &woken) != pdPASS) {
		queue_dropped++;
	}
	portYIELD_FROM_ISR(woken);    /* UI task chạy ngay khi ISR kết thúc */
}

static void rfid_task(void *arg)
{
	TickType_t last_wake = xTaskGetTickCount();
	for (;;) {
		vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(100));  /* chu kỳ không trôi */
		if (app_rfid_poll(&event)) xQueueSend(event_queue, &event, portMAX_DELAY);
	}
}
```

**Máy trạng thái dạng switch-case** (`app.c`):

```c
switch (serial_status) {
case SERIAL_PENDING:
	if (now_ms - pending_since_ms >= STARTUP_WAIT_MS) enter_error(now_ms);
	break;
case SERIAL_OK:
	if (now_ms - last_heartbeat_ms > HEARTBEAT_TIMEOUT_MS) enter_error(now_ms);
	break;
case SERIAL_ERR:
	/* nhấp nháy LED đỏ, chờ reset */
	break;
}
```
