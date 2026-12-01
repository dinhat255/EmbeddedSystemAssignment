"""Generate one VS Code C/C++ compilation database for the F103 and F407 builds."""

import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
COMPILER = Path(
    "D:/stm32cubeide_1.7.0/STM32CubeIDE/plugins/"
    "com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32."
    "9-2020-q2-update.win32_2.0.0.202105311346/tools/bin/"
    "arm-none-eabi-gcc.exe"
)

PROJECTS = {
    "RFID_Attendance_F103": {
        "flags": ["-mcpu=cortex-m3", "-mthumb"],
        "defines": ["DEBUG", "USE_HAL_DRIVER", "STM32F103xB"],
        "includes": [
            "Core/Inc",
            "Drivers/STM32F1xx_HAL_Driver/Inc",
            "Drivers/STM32F1xx_HAL_Driver/Inc/Legacy",
            "Drivers/CMSIS/Device/ST/STM32F1xx/Include",
            "Drivers/CMSIS/Include",
        ],
        "source_dirs": ["Core", "Drivers"],
    },
    "RFID_Attendance_F407": {
        "flags": [
            "-mcpu=cortex-m4",
            "-mfpu=fpv4-sp-d16",
            "-mfloat-abi=hard",
            "-mthumb",
        ],
        "defines": ["DEBUG", "USE_HAL_DRIVER", "STM32F407xx"],
        "includes": [
            "Core/Inc",
            "Drivers/CMSIS/Include",
            "Drivers/STM32F4xx_HAL_Driver/Inc",
            "Drivers/CMSIS/Device/ST/STM32F4xx/Include",
            "Drivers/STM32F4xx_HAL_Driver/Inc/Legacy",
            "Middlewares/Third_Party/FreeRTOS/Source/include",
            "Middlewares/Third_Party/FreeRTOS/Source/portable/GCC/ARM_CM4F",
        ],
        "source_dirs": ["Core", "Drivers", "Middlewares"],
    },
}


def main() -> None:
    if not COMPILER.is_file():
        raise SystemExit(f"ARM compiler not found: {COMPILER}")

    commands = []
    for project_name, config in PROJECTS.items():
        project = ROOT / project_name
        debug = project / "Debug"
        for source_dir in config["source_dirs"]:
            for source in sorted((project / source_dir).rglob("*.c")):
                arguments = [
                    str(COMPILER),
                    *config["flags"],
                    "-std=gnu11",
                    *(f"-D{symbol}" for symbol in config["defines"]),
                    *(f"-I{project / include}" for include in config["includes"]),
                    "-c",
                    str(source),
                ]
                commands.append(
                    {
                        "directory": str(debug),
                        "file": str(source),
                        "arguments": arguments,
                    }
                )

    target = ROOT / "compile_commands.json"
    target.write_text(json.dumps(commands, indent=2) + "\n", encoding="utf-8")
    print(f"Wrote {len(commands)} entries to {target}")


if __name__ == "__main__":
    main()
