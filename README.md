# Embedded System Assignment

STM32 RFID attendance logger. An RC522 reader identifies a card, the STM32 sends its UID over UART to a Python server, and the server looks the card up in a CSV database and records daily attendance. The firmware runs on STM32F407 hardware and on an STM32F103 Blue Pill simulated in Wokwi. A notebook produces attendance statistics.

## Contents

- `RFID_Attendance_F407/`: STM32CubeIDE project for STM32F407VGT6 / STM32F407G-DISC1.
- `RFID_Attendance_F103/`: STM32CubeIDE project for STM32F103C8T6 with a Wokwi Blue Pill circuit.
- `Serial-Server/`: Python UART server.
- `Database/`: CSV data used by the server.
- `statistics/`: attendance statistics notebook and chart outputs.
- `tools/`: helper script that regenerates `compile_commands.json` for VS Code IntelliSense.
- `tests/f407_sil/`: host (software-in-the-loop) test of the F407 and F103 application logic.
- `tests/server/`: unit tests of the Python server.
- `docs/test_logs/`: saved output of the host tests.
- `docs/F407_wiring_and_test.md`: F407 wiring, bench test checklist and measurement procedure (Vietnamese).

## Open and build

In STM32CubeIDE, choose **File > Import > General > Existing Projects into Workspace**. Select the `RFID_Attendance_F407` directory as the root directory, then build the `Debug` configuration. The `.project`, `.cproject`, `.ioc`, startup assembly, linker scripts, HAL sources, and application sources are included.

The project was imported and built successfully with the STM32CubeIDE installation at `D:\stm32cubeide_1.7.0` (0 errors, 0 warnings). The firmware output is `RFID_Attendance_F407/Debug/RFID_Attendance_F407.elf`.

The F407 `.ioc` targets STM32F407VGT6. Editing and regenerating it may require the STM32Cube FW_F4 package specified by the configuration. Back up application changes before regenerating code. The USB Host middleware was removed from the F407 source tree because the application never used it; the `.ioc` still enables USB_HOST, so disable USB_HOST and set the NVIC priority group to 4 bits in CubeMX before regenerating, or remove `MX_USB_HOST_Init()` again afterwards.

## F407 firmware architecture

Wiring, the bench test checklist and the measurement procedure are in [docs/F407_wiring_and_test.md](docs/F407_wiring_and_test.md). The RC522 (PB4, PB5, PD7, PB3), the LCD (PB8, PB9), the buzzer (PD6) and their 5V/3V/GND supplies are all on header P2; only the USB-UART link (PA2, PA3) uses header P1.

The F407 application can run under two schedulers. Both use the same application code (`Core/Src/app.c`), so their measurements can be compared directly. Select one in `Core/Inc/app_config.h` and rebuild:

| `APP_USE_RTOS` | Scheduler | File |
|---|---|---|
| `1` (default) | FreeRTOS | `Core/Src/sched_rtos.c` |
| `0` | Periodic round-robin super loop with interrupts | `Core/Src/sched_superloop.c` |

Common rules:

- Interrupt handlers only create events. The UART interrupt assembles a line and the button interrupt records a press; neither touches the LCD, LEDs, buzzer or application state.
- `app.c` owns all state and is only called from one context: the super loop, or the FreeRTOS UI task. Shared data between contexts is limited to the event queue.
- The buzzer plays non-blocking patterns, so no step waits in `HAL_Delay()`.
- The serial link has three states: `PENDING` (waiting up to 10 s for the first heartbeat, countdown on the LCD), `OK`, and `ERR` (no heartbeat for 6 s; the red LED blinks until the board is reset).

**Super loop (`APP_USE_RTOS = 0`).** Every 10 ms the loop handles queued events, polls the RC522 when its 100 ms slot is due, and runs the timeouts. It then sleeps with `WFI` until the next slot. The two interrupts share a small event queue, guarded by a short masked section because the UART interrupt can preempt the button interrupt.

**FreeRTOS (`APP_USE_RTOS = 1`).** FreeRTOS kernel V11.1.0, `heap_4`, 1 kHz tick shared with the HAL tick in `SysTick_Handler`.

| Task | Priority | Runs when | Work |
|---|---|---|---|
| UI | 3 | an event arrives, or every 10 ms | application logic, LCD, LEDs, buzzer, UART transmit |
| RFID | 2 | every 100 ms (`vTaskDelayUntil`) | `MFRC522_Check()`, queues card events |
| STAT | 1 | every 5 s | updates and prints the statistics |
| Idle | 0 | otherwise | `WFI` |

The UART (priority 6) and button (priority 7) interrupts post events with `xQueueSendFromISR()`, so a server response wakes the UI task immediately and preempts the RFID task. Interrupts that call FreeRTOS functions must have a priority number of 5 or higher (`configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY`).

### Measurements (Live Expressions)

TIM2 provides 1 µs timestamps. Every 5 s the firmware copies its statistics into the globals `g_app_report` and `g_sched_report`; watch them in STM32CubeIDE with **Window > Show View > Live Expressions** during a debug session (read over SWD, no extra wiring). The same report is also sent to `printf()` (SWV/ITM port 0), but SWV cannot be used with this wiring because PB3 is the RC522 SCK. The reports contain:

- super loop: CPU load, overrun count, cycle start lateness against the 10 ms grid (drift), and cycle body time (WCET);
- FreeRTOS: CPU share and minimum free stack of each task, and minimum free heap;
- both: `resp->lcd` (server response received to LCD updated), `card->uart` (card read to UID sent), `button` (button interrupt to mode changed), `rfid_poll` (one `MFRC522_Check()`), and `rfid_late` (RC522 poll start against its 100 ms grid).

Flash and RAM of the two builds (STM32CubeIDE 1.7.0, GCC 9-2020-q2, `-O0`):

| Build | text | data | bss |
|---|---|---|---|
| Super loop | 29,812 B | 120 B | 2,752 B |
| FreeRTOS | 40,056 B | 128 B | 15,152 B (12 KB kernel heap) |

### Host test

`python tests/f407_sil/run_sil.py` compiles `app.c`, `buzzer_util.c` and `lcd_util.c` with a mocked HAL and an LCD model of the board's size (F407 20x4, F103 16x2), then checks the startup countdown, heartbeat, read and save responses, duplicate-card filter, mode button debounce, buzzer timing, line overflow, both error timeouts, and on F407 the 20x4 screen layout. Every passed check is printed; add `--quiet` to print only failures and the total. It needs `gcc` on `PATH`.

The server tests need no board or serial port:

```powershell
Serial-Server/.venv/Scripts/python.exe -m unittest discover -s tests/server -v
```

## Simulate the F103 version

The F103 port uses the F407 application, RC522 driver, buzzer/LCD helpers,
and superloop scheduler (`APP_USE_RTOS=0`). Its clock, HAL, pin mapping,
LCD transport, and Wokwi SPI/UART adapters remain specific to F103.
The F407 RTOS scheduler is not included in this port.
F103 timestamps use DWT, so its superloop busy-waits between slots to keep
the cycle counter running. The reported busy fraction measures task bodies,
not total CPU activity or power consumption.

Host checks can run without Wokwi:

```powershell
python tests/f407_sil/run_sil.py --board f103
python tests/f407_sil/run_sil.py --board f407
```

These checks compile each board's application with mocked peripherals; they
do not emulate the MCU, SPI reader, or physical RC522 module. On 2026-12-06
the F407 suite passed 86 checks and the F103 suite 84 checks.
Circuit validation of this port remains pending because the local Wokwi
license has expired. After renewing it, verify READ, SAVE, and server replies
with the steps below.

1. Import `RFID_Attendance_F103` into STM32CubeIDE using **File > Import > General > Existing Projects into Workspace**. Build the `Debug` configuration.
2. Open that same directory in VS Code. Install/activate the **Wokwi for VS Code** extension, then run **Wokwi: Start Simulator** from the command palette. `wokwi.toml` loads the CubeIDE `Debug/RFID_Attendance_F103.elf`; `diagram.json` contains the Blue Pill, RC522, LCD, mode button, LEDs, buzzer, and serial wiring. The F103 Wokwi LCD uses 4-bit GPIO mode because the Blue Pill I2C LCD is unreliable in Wokwi. The `i2c-lcd.c` file name is kept for CubeIDE source-list compatibility.
3. For the Python database server, install `Serial-Server/requirements.txt`, start Wokwi first, then run `python main.py` from the `Serial-Server` directory. The server defaults to Wokwi's `rfc2217://localhost:4000` serial port. For physical hardware, set the `SERIAL_PORT` environment variable to the appropriate COM port.
4. Wait for the green **READ** LED and `RFID Mode: READ` on the LCD. Click the RC522 module to open its control panel, select **Green Card**, then click **Tap**. For debugging, turn on **Hold** so the card remains on the reader. Selecting a card alone does not present it to the reader. The green card UID is `11 22 33 44`; it is registered as `Nguyen Minh Nhat` in the current database, so a successful READ scan displays that user and logs attendance.
5. To register a new card, select a different card, press the blue **READ / SAVE** button (or M) to enter SAVE mode, then present it. Check that `Database/uid.csv` contains the UID, then fill in `user_name` and `user_id`. Return to READ mode and present the card again. Wokwi's Python server log shows `<- Received from STM32:  0 11 22 33 44` in READ mode for the green card.

Start the server during the initial connection countdown. If the firmware
enters `SERIAL_ERR` before receiving a heartbeat, restart the simulation with
the server ready; this application does not automatically leave that state.

The CSV files in `Database/` include clearly labeled 2026 demo data for statistics and a Wokwi test scan. See `Database/README.md` for the data policy and the optional demo generator.

### If the yellow WAIT LED stays on

The LCD message `Waiting for / Serial connect` means the F103 firmware has not received the Python server heartbeat (`H|STM32PY`). Start the Wokwi simulator from the `RFID_Attendance_F103` directory first and keep its tab visible. In PowerShell, verify that Wokwi opened the RFC2217 port:

```powershell
Test-NetConnection localhost -Port 4000
```

Then start the server from `Serial-Server` with the project's virtual environment:

```powershell
cd 'Serial-Server'
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\python.exe -u main.py
```

`TcpTestSucceeded` must be `True` before starting the server. Once it prints `Serial PORT:` and `Heartbeat started`, the yellow LED should turn off and the green READ LED should turn on. If plain `python main.py` fails with `ModuleNotFoundError: No module named 'pandas'`, use the `.venv` interpreter shown above.

## Hardware notes

The F103 simulation uses GPIO SPI timing on PA5/PA6/PA7 with CS PA4 and RC522 reset PB8. The LCD has RS/E on PB12/PB13 and D4-D7 on PB14/PB15/PA1/PA2. USART1 transmits on PA9 at 9600, and GPIO timing receives on PA10. The mode button uses PA0, buzzer PA8, and four state LEDs PB0/PB1/PB10/PB11. Set `WOKWI_SOFT_UART` and `WOKWI_SOFT_SPI` to 0 in `Core/Inc/defines.h` for physical STM32F103 hardware with USART1/SPI1; connect RC522 reset to PB8.

The Python server defaults to 9600 for the F103 simulation; set `SERIAL_BAUD=115200` when using the F407 firmware or hardware configured for 115200. Both boards use the same UART protocol (`H|STM32PY`, `0 UID`, `1 UID`, `R|...`, `S|...`).

The F103 and F407 projects use the same RC522 card logic in `Core/Src/MFRC522.c`. Each project's `Core/Inc/mfrc522_port.h` contains its own SPI transfer, chip-select and reset setup. F103 uses GPIO SPI timing in Wokwi; F407 uses hardware SPI1. Keep both copies of `MFRC522.c` in sync when changing card protocol behavior; do not copy one board's port header or `main.c` onto the other board.

Wokwi currently does not simulate STM32F407, so use the F103 project for the circuit simulation.

## RC522 driver

`Core/Src/MFRC522.c` and `Core/Inc/MFRC522.h` are this project's own driver and are identical in both firmware projects. The application uses two calls:

- `MFRC522_Init()`: soft-resets the reader, sets its timer (about 15 ms receive timeout), 48 dB receiver gain, 100% ASK modulation and CRC preset 0x6363, then turns on the antenna drivers.
- `MFRC522_Check(uid)`: sends REQA, expects a 16-bit ATQA, runs cascade level 1 anticollision, checks the BCC byte, and sends HLTA to the card on success. It returns `MI_OK` with `uid[0..3]` = UID and `uid[4]` = BCC, otherwise `MI_NOTAGERR` or `MI_ERR`.

Register values and command sequences follow the public specifications:

- NXP, *MFRC522 Standard performance MIFARE and NTAG frontend*, datasheet: <https://www.nxp.com/docs/en/data-sheet/MFRC522.pdf>
- ISO/IEC 14443-3, *Identification cards — Contactless integrated circuit cards — Proximity cards — Part 3: Initialization and anticollision*

## Third-party components

### FreeRTOS

`RFID_Attendance_F407/Middlewares/Third_Party/FreeRTOS/Source` contains the unmodified files of the FreeRTOS kernel V11.1.0 that the F407 build uses (`tasks.c`, `queue.c`, `list.c`, `heap_4.c`, the GCC ARM_CM4F port and the headers), from <https://github.com/FreeRTOS/FreeRTOS-Kernel>. Copyright Amazon.com, Inc. or its affiliates, MIT license; see `LICENSE.md` in that folder.

### I2C LCD driver

`RFID_Attendance_F407/Core/Src/i2c-lcd.c` and `Core/Inc/i2c-lcd.h` are based on the STM32 HAL I2C LCD (HD44780 + PCF8574) example published by ControllersTech (<https://controllerstech.com>). This project changed `lcd_clear()` to use the HD44780 clear command and extended `lcd_put_cur()` to rows 3 and 4 of a 20x4 display. The F103 build keeps the same function names but uses its own 4-bit GPIO driver for Wokwi.

### STMicroelectronics

STM32 HAL drivers, CMSIS, startup files and linker scripts are provided by STMicroelectronics and keep their original notices in each file header. The F407 project also includes the `LICENSE.txt` files under `RFID_Attendance_F407/Drivers/`.

### Python packages

The serial server and the statistics notebook use `pyserial`, `pandas`, `numpy`, `matplotlib`, and `ipykernel`; versions are pinned in `Serial-Server/requirements.txt` and `statistics/requirements.txt`. Each package is distributed under its own license.
