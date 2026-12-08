# Firmware source

This is the initial PlatformIO/Arduino build baseline.

## Current scope

- Build target: generic ESP32 (esp32dev) for the ESP32-WROOM-32 class MCU.
- Serial boot confirmation at 115200 baud.
- No display, touch, SD, RGB, or Wi-Fi hardware is initialized yet.

## Hardware safety

The product target is the ESP32-2432S024R CYD. The generic ESP32 target is used only
to establish a reproducible MCU build while the exact board revision and exposed
GPIOs are verified. Do not wire peripherals or enable board-specific drivers from
this baseline. Keep all physical pin assignments unset until verified.

## Architecture rules

- Keep the main loop non-blocking.
- Keep hardware behind interfaces so logic can be host-tested.
- Do not assume a full-screen framebuffer is available.
- Mark physical behavior as hardware-pending until tested on the actual board.
