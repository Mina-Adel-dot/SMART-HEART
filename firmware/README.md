# ESP32 Firmware

**Status:** STARTER BASELINE EXISTS OUTSIDE THIS REPOSITORY — migration/refactor and automated tests pending.

Target: ESP32-2432S024R CYD, 240×320 display, no external PSRAM.

Planned modules:
- board abstraction and runtime capability detection where possible
- display driver and partial-render UI engine
- touch input abstraction
- HOME / MOOD / ARCHIVE screens
- RGB lighting controller with non-blocking animation
- Wi-Fi provisioning and reconnect manager
- cloud protocol client and command acknowledgement queue
- bounded media downloader and SD archive
- diagnostics, watchdog strategy, and OTA update path

Rules:
- Keep UI and network operations non-blocking.
- Avoid full-screen framebuffer assumptions.
- Do not freeze GPIO assignments until board revision and exposed pins are physically checked.
- Keep display, touch, SD, and RGB hardware behind interfaces so host-side tests and mocks can exercise business logic.
- Physical behavior remains HARDWARE PENDING until tested on the ordered board.
