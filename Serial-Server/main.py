"""UART attendance server."""

import os
import serial
from utils import csv_util as CSV_UTIL
import time
import threading

# Wokwi exposes USART1 through RFC2217. Set SERIAL_PORT to a COM port
# when running against a physical board instead.
SERIAL_PORT: str = os.getenv("SERIAL_PORT", "rfc2217://localhost:4000")
SERIAL_BAUD: int = int(os.getenv("SERIAL_BAUD", "9600"))

# HEARTBEAT_CODE used as Handshake mechanism between STM32 and Serial-Server
# this code is just an example and also it definitely should be stored in .env 
HEARTBEAT_CODE = "STM32PY"

CSV_UTIL.Initialize_DB()
serial_lock = threading.Lock()


def heartbeat_thread(ser: serial.Serial, stop: threading.Event):
    while not stop.is_set():
        try:
            with serial_lock:
                heartbeat_str = f"H|{HEARTBEAT_CODE}\n"
                ser.write(heartbeat_str.encode())
            stop.wait(2)
        except (serial.SerialException, OSError) as e:
            print(f"Heartbeat thread error: {e}")
            break

""" 
COMMUNICATION PROTOCOL:

    1) from SERIAL-SERVER to STM32 
        String Structure: "{CODE}|{MSG}"
        
            CODE:
                Definition:
                    Code to clarify the response. Either Hearbeat, Read or Save.

                Types:
                    H: Hearbeat (Every 2 seconds to keep Serial Communication) 
                    R: Read Response
                    S: Save Response
                        

            MSG:
                Definition:
                    Message from Serial Server.

                Types:
                    For Read:
                        ERR: User not found
                        {USER_INFO}: Found user information (e.g. "Nguyen Minh Nhat-2319001")
                            
                    For Save: 
                        ERR: Saving failed
                        DUP: Duplicate. UID already saved
                        OK: UID saved to database
        Examples: 
            "H|STM32PY" (Auth code to keep serial connection)
            
            "R|Nguyen Minh Nhat-2319001" (UID information response)
            "R|ERR" (UID not found)
            
            "S|ERR" Saving failed
                etc.
                
            
    2) from STM32 to SERIAL-SERVER
        String Structure: "{CODE} {UID}"
        
            CODE:
                Definition:
                    Code to clarify to the Serial Server what should be done with received UID. Either Read and send back information or Save to the database

                Types:
                    0: Read (to read UID and send response of user information)
                    1: Save (to save UID to database)
            UID: 
                Definition:
                    4 byte UID information from RFID card
                    
        Examples:
            "1 11 22 33 44" (Save UID to database)
            "0 11 22 33 44" (Read card from database and respond with info)
"""

def handle_line(ser: serial.Serial, data: str) -> None:
    if data == "HB":
        return
    fields = data.split(" ", 1)
    if len(fields) != 2 or not fields[1]:
        return
    rfid_mode, card_uid_str = fields
    print(f"<- Received from STM32:  {data}")
    if rfid_mode == "1":
        CSV_UTIL.save_db(ser, card_uid_str, lock=serial_lock)
    elif rfid_mode == "0":
        CSV_UTIL.read_db(ser, card_uid_str, lock=serial_lock)


try:
    while True:
        stop = threading.Event()
        heartbeat = None
        try:
            with serial.serial_for_url(SERIAL_PORT, baudrate=SERIAL_BAUD, timeout=1) as ser:
                print("Serial PORT:", ser.name)
                heartbeat = threading.Thread(
                    target=heartbeat_thread, args=(ser, stop), daemon=True
                )
                heartbeat.start()
                print(f"Heartbeat started: sending '{HEARTBEAT_CODE}' to STM32")
                while True:
                    # Line noise (e.g. a floating RX pin while the board resets)
                    # must not stop the server; handle_line() ignores bad lines.
                    data = ser.readline().decode("utf-8", errors="replace").strip()
                    if data:
                        handle_line(ser, data)
        except (serial.SerialException, OSError) as e:
            print(f"Serial connection lost ({e}); retrying in 2 seconds")
        finally:
            stop.set()
            if heartbeat is not None:
                heartbeat.join(timeout=1)
        time.sleep(2)
except KeyboardInterrupt:
    print("Stopped by user")
