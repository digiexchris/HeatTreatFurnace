# Firmware Development

## Prerequisites

### ESP-IDF 5.5.7

ESP-IDF v5.5.7 must be installed and configured. It is recommended to use vscode and the Espressif ESP-IDF extension.

For other systems, install ESP-IDF following the [official guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/get-started/index.html).

### System Dependencies

Install required system packages:

```bash
sudo apt-get install libbsd-dev cmake ninja-build
```

## Project Structure

```
firmware/
├── lib/                 # Shared code, for the ESP32 and the PC
├── esp32/               # Main controller application, for the ESP32-S3
│   └── components/      # ESP32-only components
├── esp32-test/          # Tests of the ESP32-only components, on an emulated ESP32-S3
├── hardware-simulator/  # A second ESP32 that stands in for the furnace
├── simulator/           # The controller and a simulated furnace, on a PC
└── test-app/            # Unit tests, on a PC
```

## Setup

1. Activate ESP-IDF environment:
```bash
source $IDF_PATH/export.sh
```

2. For the unit tests and simulator (host, from the repository root):
```bash
cmake --preset test-app && cmake --build --preset test-app && ctest --preset test-app
cmake --preset simulator && cmake --build --preset simulator
```

3. For esp32 app (ESP32 hardware):
```bash
cd firmware/esp32
idf.py build
idf.py flash
idf.py monitor
```

Settings are in `sdkconfig.defaults`, and the pins are under "Furnace pins" in `idf.py menuconfig`. After changing the defaults, delete `sdkconfig` and build again. ESP-IDF downloads LittleFS on the first build, at the commit given in `components/LittleFsStorage/idf_component.yml`.

To test storage, including cutting the power partway through writes, on emulated boards (needs `idf_tools.py install qemu-xtensa`):
```bash
firmware/esp32-test/run.sh
```

4. To test the controller without a furnace, a second ESP32 can stand in for the hardware: see [hardware-simulator](hardware-simulator/README.md)

## Component Organization

- **`firmware/lib/`**: Hardware-agnostic code that works on both the ESP32 and a PC. Use only standard C/C++ libraries, no ESP-IDF APIs.
- **`firmware/esp32/components/`**: ESP32-specific components that require hardware drivers or ESP-IDF APIs not available on Linux.

## Testing

`test-app` holds the unit tests, which use doctest and run on a PC. They cover `firmware/lib/`. The components in `firmware/esp32/components/` need ESP-IDF, so `esp32-test` tests them on an emulated ESP32-S3.

To see which code the unit tests run:
```bash
firmware/tools/coverage.sh
```
It builds and runs the tests, prints the coverage of each file, and writes a page to `build/coverage/html/index.html` that shows the lines and branches never run. Coverage only shows what the tests run, not whether they check the result. The report leaves out the parts of the simulator that the unit tests don't build: its web server, file access and startup.

## CMake Presets

CMake presets are configured in `CMakePresets.json`:
- `test-app`: unit tests with coverage
- `test-app-sanitize`: unit tests with the address and undefined-behaviour sanitizers
- `simulator`: the simulator

The ESP32 application is a separate ESP-IDF project, built with `idf.py`, not a preset.

