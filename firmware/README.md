# ESP32 Firmware

**Status:** PlatformIO baseline builds successfully. Hardware integration remains pending physical board verification.

Target: ESP32-2432S024R CYD, **landscape 320×240 logical display**, no external PSRAM.

## Current implementation

- Generic ESP32 compile baseline using the `esp32dev` PlatformIO profile.
- Serial boot confirmation at 115200 baud.
- Hardware-independent message domain model and protocol-v1 validation.
- Bounded in-memory message archive with duplicate detection and delivery/read state transitions.
- Platform-independent binary message codec (SHM1) with strict bounds, validation, and corruption/truncation rejection.
- Platform-independent archive snapshot codec (SHAR) with record framing, CRC32 integrity checks, and restore validation.
- Bounded outbound quick-action queue with atomic storage persistence, stable event IDs, catalog-v1 validation, CRC32-protected snapshots, and protocol-v1 JSON frame encoding.
- Transport-independent quick-action outbox that sends the oldest queued event and retains it after send failure or successful socket write until an authenticated Cloud acceptance is validated by the network adapter and acknowledged to the queue.
- Hardware-independent RGB lighting effects and 8-bit PWM level conversion.
- Hardware-independent lighting controller with non-blocking time-based updates.
- Main runtime starts a RubyRed breathing effect and reports calculated RGB levels once per second over Serial.
- Native C++ tests for message validation, message and archive encoding/decoding, lighting behavior, and controller timing.

## Planned modules

- runtime lifecycle and diagnostics
- persistent message storage adapter (the current archive is RAM-only)
- RGB hardware output adapter with non-blocking animation
- Wi-Fi provisioning and reconnect manager
- Cloud Worker WebSocket client, authenticated acceptance-frame validation, and command acknowledgement integration
- landscape display driver and partial-render UI engine
- touch input abstraction with rotation-aware coordinate transformation and calibration
- HOME / INBOX / QUICK ACTIONS / LIGHTING / TIMELINE screens
- bounded media downloader and SD archive
- watchdog strategy and OTA update path

## Engineering rules

- Device UI is landscape-first; baseline logical viewport is 320×240. Verify actual display rotation and touch mapping together on the physical board.
- Keep UI, animation, and network operations non-blocking.
- Keep hardware behind interfaces so business logic can be host-tested.
- Avoid full-screen framebuffer assumptions.
- Do not freeze GPIO assignments until the exact CYD revision and exposed pins are physically checked.
- Do not enable RGB GPIO output until the LED driver circuit and pin assignments are verified.
- Never log credentials, access tokens, or private URLs.
- Physical behavior remains **HARDWARE PENDING** until tested on the actual board.

See [Device Landscape UI Specification](../docs/ui/DEVICE-LANDSCAPE-UI.md) for the screen layout and interaction rules.

## Run native core tests

From this directory, with CMake and a C++ compiler installed:

```powershell
cmake -S .\tests -B .\tests\build
cmake --build .\tests\build
ctest --test-dir .\tests\build --output-on-failure
```
