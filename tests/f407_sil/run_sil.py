"""Build and run the F103/F407 application test on the host (software-in-the-loop).

The real app.c, buzzer_util.c and lcd_util.c are compiled with a mocked HAL
(mock/main.h) and a 16x2 LCD model (mocks.c). Firmware headers include
"main.h" with quotes, so the sources are copied next to the mock first.

Usage, from the project root:  python tests/f407_sil/run_sil.py
Select the F103 port with: python tests/f407_sil/run_sil.py --board f103
Needs gcc on PATH (for example MinGW-w64 or MSYS2).
"""

import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
SOURCES = ["app.c", "buzzer_util.c", "lcd_util.c"]
HEADERS = ["app.h", "app_config.h", "buzzer_util.h", "lcd_util.h", "i2c-lcd.h",
           "defines.h", "trace.h", "MFRC522.h"]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--board", choices=["f103", "f407"], default="f407")
    args = parser.parse_args()
    core = HERE.parents[1] / f"RFID_Attendance_{args.board.upper()}" / "Core"
    print(f"Testing {args.board.upper()} application with mocked peripherals", flush=True)
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        for name in SOURCES:
            shutil.copy(core / "Src" / name, work)
        for name in HEADERS:
            shutil.copy(core / "Inc" / name, work)
        for name in ["test_app.c", "mocks.c"]:
            shutil.copy(HERE / name, work)
        shutil.copy(HERE / "mock" / "main.h", work)

        exe = work / "test_app.exe"
        build = ["gcc", "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter",
                 "-I", str(work), "-o", str(exe), "test_app.c", "mocks.c", *SOURCES]
        if subprocess.run(build, cwd=work).returncode != 0:
            print("build failed")
            return 1
        return subprocess.run([str(exe)], cwd=work).returncode


if __name__ == "__main__":
    sys.exit(main())
