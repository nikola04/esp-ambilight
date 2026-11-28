# Architecture and Agent Guidelines

This document describes the intended system boundaries and the rules that contributors and AI coding agents should follow. It is an architectural guide, not a claim that planned features are already implemented.

## 1. System responsibilities

The system has three logical parts:

1. **macOS application** — captures the display, extracts colors, maps screen regions to physical LEDs, and sends RGB frames.
2. **ESP32 firmware** — receives and validates RGB frames, manages lighting state, and drives the LED strip.
3. **HomeKit control** — provides user-facing control such as power, brightness, and operating mode.

Image capture and color extraction belong on macOS. The ESP32 should receive compact, precomputed color data; it should not receive full screenshots or perform display-image analysis.

The intended data paths are:

```text
macOS app
  ScreenCaptureKit
       |
  Frame processing
       |
  LED-zone color mapping
       |
  RGB frames over local Wi-Fi (planned UDP)
       v
ESP32 network layer
       |
  Frame validation
       |
  Lighting logic
       |
  LED driver
       v
Addressable LED strip
```

```text
Apple Home / Controller
       |
    HomeKit
       |
  HomeKit adapter
       |
  Lighting logic
       |
  LED driver
```

UDP is intended for frequent, low-latency color frames. HomeKit is a control plane; it must not be used to stream every animation frame.

## 2. Firmware modules

The current source tree is organized around these modules:

- **`main.cpp`** — ESP-IDF application entry point (`app_main`) and top-level initialization. Keep business logic out of this file.
- **`drivers/`** — hardware-facing code, especially the addressable LED driver. Keep network and HomeKit details out of this layer.
- **`lightning/`** — lighting state and behavior: power, brightness, operating mode, static colors, and application of incoming color frames. The directory name `lightning/` is intentional; do not rename it to `lighting/` without an explicit request.
- **`network/`** — Wi-Fi connection management, reconnection, device discovery (planned mDNS), and the frame transport (planned UDP).
- **`homekit/`** — HomeKit accessory/services and translation of HomeKit callbacks into lighting-control operations.
- **`components/`** — external or reusable ESP-IDF components.

Directories may be empty or only partially implemented. Inspect the actual source before assuming a module exists or is complete.

## 3. Dependency rules

Keep dependencies moving toward the hardware abstraction:

```text
main
 ├── network ──┐
 ├── homekit ──┼──> lightning ───> drivers
 └─────────────┘
```

- `drivers` must not depend on `network` or `homekit`.
- `lightning` owns lighting state and exposes a small API to other modules. It should not know about UDP sockets or HomeKit callback types.
- `network` parses transport data and passes validated commands/frames to `lightning`.
- `homekit` translates accessory commands into calls to `lightning`.
- `main.cpp` wires modules together and starts required services; it should not become a central implementation dump.

Prefer narrow interfaces and explicit ownership of shared state. Avoid circular dependencies and global mutable state unless required by an ESP-IDF API.

## 4. Runtime and reliability

Use ESP-IDF and FreeRTOS facilities rather than introducing an Arduino framework. Keep the number of FreeRTOS tasks small until measurements justify more concurrency. Use the ESP-IDF event loop for Wi-Fi events where appropriate.

The firmware should handle at least these conditions as the relevant modules are implemented:

- Wi-Fi disconnect and reconnect.
- Malformed, truncated, or unexpected network packets.
- Frames with an invalid LED count or unsupported protocol version.
- A timeout when incoming color frames stop.
- HomeKit power or brightness changes while Ambilight frames are arriving.
- LED-driver initialization or update failures.

Define deterministic behavior for frame timeout and conflicts between HomeKit state and incoming Ambilight frames. Do not silently invent that behavior; document the selected policy when implementing it.

## 5. Implementation guidance

- Use C++ for application code and ESP-IDF APIs for hardware, networking, and system integration.
- Keep `app_main` C-compatible with `extern "C"`.
- Include the headers that directly declare the APIs being used. ESP-IDF FreeRTOS headers require `freertos/FreeRTOS.h` before `freertos/task.h`.
- Register new source files and component dependencies in the appropriate `CMakeLists.txt` files.
- Do not hardcode unconfirmed hardware choices. The LED strip model, LED count, external data GPIO, and power supply are still undecided.
- GPIO8 is currently used for the onboard LED blink test only. Do not reuse it as the external LED data pin without checking the exact board and its pin constraints.
- Treat the UDP packet layout, port, discovery name, and provisioning method as undecided until specified and implemented on both ends.
- Keep documentation accurate: clearly distinguish implemented behavior from planned behavior.

## 6. Current scope

This repository currently contains the ESP32 firmware project. The macOS application is a separate system component and is not assumed to exist in this repository. The current confirmed firmware behavior is the onboard LED blink test on the ESP32-C3 SuperMini; the network, external LED, and HomeKit modules remain planned work.
