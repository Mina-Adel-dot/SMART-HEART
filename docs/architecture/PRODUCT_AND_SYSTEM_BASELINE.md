# SMART HEART — Product and System Baseline

**Status:** Working baseline, 2026-12-08

## Product
SMART HEART is a rechargeable, two-way connected desk companion. A companion web app sends messages and media and controls mood/heart-light behavior. The embedded device presents messages and an archive on a touchscreen and renders ambient RGB heart lighting. It should remain useful during temporary network outages.

## Delivery objective
Complete and verify cloud, web, firmware, protocol, simulator, tests, and documentation to a software release-candidate state before the ordered hardware arrives. Physical bring-up and board-specific validation remain hardware-dependent.

## Current ordered hardware baseline — V3
- ESP32-2432S024R 2.4-inch CYD touchscreen board, 240×320, ESP32-WROOM, no external PSRAM.
- Display controller: ILI9341 or ST7789; exact controller **[VERIFY ON HARDWARE]**.
- Backlight control: GPIO27; do not allocate to RGB PWM.
- Expected resistive XPT2046 touch: shared SPI GPIO12/13/14, CS GPIO33, IRQ GPIO36 **[VERIFY ON HARDWARE]**.
- Some variants use capacitive I2C touch (SDA33/SCL32); identify the actual variant before final pin mapping.
- Onboard microSD slot; planned 16GB/32GB Class 10 card **[VERIFY ON HARDWARE]**.
- Optional 8Ω, 1W speaker.
- UI tabs: HOME, MOOD, ARCHIVE. No physical user controls are assumed.
- Heart lighting: single-sided FR4 PCB, 15×15 cm, 15 diffused 5mm RGB common-cathode LEDs around the heart perimeter.
- RGB driver: three independent high-side dual-transistor stages (NPN 2N2222A + PNP BC327-40) with 2.2kΩ, 680Ω, and 10kΩ driver resistors; independent current limiting planned as 330Ω red and 180Ω green/blue. Validate topology, transistor pinout, LED forward voltages, and current before PCB release.
- Power concept: two protected 18650 cells in parallel, 3A fuse, 5V 2A USB-C UPS/power-path module, main switch, and separate 5V branches for CYD and LED driver. Verify power-path, protection, voltage-drop, thermal, and brownout behavior.

## Pin allocation warning
Do not use the old Revision 1.0 ESP32 DevKit V1 pinout as the CYD pinout. GPIO27 is reserved for display backlight. GPIO3 is UART0 RX/programming and must not be casually assigned. RGB PWM pins are not approved until the exact CYD board revision, exposed headers, and onboard peripherals are checked. Unresolved GPIO assignments remain **[VERIFY ON HARDWARE]**.

## Software design constraints
1. Use a versioned, documented protocol shared by cloud, web, firmware, and simulator.
2. Separate real-time control/events from binary media transfer. Never send image/video bytes as MQTT/control payloads.
3. Use bounded memory and streaming/chunked media operations on the ESP32; do not assume PSRAM or a full-screen framebuffer.
4. Support reconnects, acknowledgements, duplicate-safe message handling, and offline local archive behavior.
5. Never embed cloud admin/service-role secrets in firmware or browser code.
6. Make firmware testable without the physical board through hardware abstraction interfaces and a mock device.
7. Mark software simulation results separately from physical hardware validation.

## Readiness labels
- **SOFTWARE VERIFIED:** validated with repeatable automated tests or simulator evidence.
- **HARDWARE PENDING:** implementation is ready, but the actual board/circuit is needed for validation.
- **BLOCKED:** an unresolved prerequisite prevents reliable implementation or verification.

A subsystem is not complete merely because source code exists. Require requirements, implementation, tests/results, documentation, a commit, and integration with dependent modules.

## Historical source note
The uploaded SMART_HEART_Project_Spec.md.txt is Revision 1.0 and describes an earlier ESP32 DevKit V1, ST7789, potentiometer, 12-LED concept. It remains useful for appearance, preliminary enclosure/manufacturing ideas, and historical intent. Its old pin map and component counts are not the current V3 electrical specification.
