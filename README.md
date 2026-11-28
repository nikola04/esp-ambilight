# Ambilight ESP32 Firmware

Firmware for a DIY Ambilight system. The ESP32-C3 receives per-LED color data from a macOS application over the local Wi-Fi network and drives an addressable LED strip.

## System overview

- **macOS app:** captures the selected display, calculates colors for LED zones, and sends RGB frames to the ESP32.
- **ESP32 firmware:** receives and validates frames, applies lighting state, and updates the LED strip.
- **Apple Home / HomeKit:** planned control interface for power, brightness, and operating mode. It is not used to stream video-derived color frames.

The macOS application and ESP32 firmware are separate parts of the system. The current repository contains the ESP32 firmware.

## Current status

- ESP32-C3 SuperMini target builds and flashes successfully.
- The onboard LED blink test works on GPIO8.
- External LED-strip control, Wi-Fi/UDP communication, macOS integration, and HomeKit are not implemented yet.

Hardware details that are not confirmed must remain configurable or marked as TODO. In particular, the LED strip type, LED count, external data GPIO, and power supply have not been finalized. GPIO8 is currently only the onboard LED test pin; do not assume it is the external LED data pin.

## Development environment

- C++ with **ESP-IDF 5.5.6**
- CMake + Ninja
- VS Code with Espressif ESP-IDF Extension

ESP-IDF 6.1 is also installed on the development machine, but this project currently targets ESP-IDF 5.5.6. Always verify the active `IDF_PATH` before building.

## Build and flash

From this directory on macOS:

```bash
source ~/esp/esp-idf-v5.5.6/export.sh
idf.py --version
idf.py build
```

Flash and monitor (replace `PORT` with the device's serial port):

```bash
idf.py -p PORT flash monitor
```

Useful VS Code commands:

- `ESP-IDF: Build your project`
- `ESP-IDF: Flash your project`
- `ESP-IDF: Monitor your device`
- `ESP-IDF: Build, Flash and Monitor`

If the build directory becomes inconsistent after changing the ESP-IDF version or project configuration:

```bash
rm -rf build
idf.py reconfigure
idf.py build
```

## Repository layout

```text
esp32/
├── CMakeLists.txt
├── sdkconfig
├── components/          # Additional ESP-IDF components
└── src/
    ├── CMakeLists.txt
    ├── main.cpp         # app_main() entry point
    ├── drivers/         # Hardware drivers
    ├── homekit/         # HomeKit integration
    ├── lightning/       # Lighting behavior (directory name is intentional)
    └── network/         # Wi-Fi, discovery, and transport
```

See [ARCHITECTURE.md](ARCHITECTURE.md) for module responsibilities, dependency rules, and implementation guidance.
