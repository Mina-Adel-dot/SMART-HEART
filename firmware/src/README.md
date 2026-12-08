# Firmware source

## Current scope

- Build target: generic ESP32 (`esp32dev`) as a reproducible compile baseline.
- Serial boot confirmation at 115200 baud.
- Hardware-independent protocol-v1 message model and validation in `message.cpp`.
- No display, touch, SD, RGB, or Wi-Fi hardware is initialized yet.

## Message validation

The core follows `protocol/schemas/message.schema.json`:
- schema version must be 1
- event and message identifiers must be UUID-shaped
- device ID must contain 1–64 ASCII letters, digits, underscores, or hyphens
- timestamp must be a valid RFC 3339-style date-time
- sender is optional and limited to 80 Unicode code points
- content is required and limited to 2,000 Unicode code points
- malformed UTF-8 is rejected
- delivery state must be pending, delivered, or read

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
