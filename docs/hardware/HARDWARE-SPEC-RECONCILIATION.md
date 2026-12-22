# Hardware Specification Reconciliation

**Date:** 2026-12-22  
**Purpose:** Prevent the preliminary conceptual specification from being mistaken for the verified hardware baseline.

## Authority order

For firmware pin assignments, board drivers, electrical connections and release claims, use this order:

1. Measurements and tests performed on the exact physical board revision.
2. The maintained [verified CYD hardware baseline](VERIFIED-CYD-HARDWARE-BASELINE.md).
3. Board-vendor schematic and revision-specific documentation, once matched to the physical board.
4. The original master engineering specification only as a preliminary product/mechanical concept.

The original master specification is explicitly preliminary and describes an ESP32 DevKit V1 plus a separate ST7789 display. The actual tested development board is different. Do not copy its GPIO table into the current firmware or PCB.

## Current physical development board

- Board: ESP32-2432S024R CYD, HW-950.
- MCU: ESP32-D0WD-V3, silicon revision 3.1.
- Flash: 4 MB.
- PSRAM: not detected.
- Display: GUITION's manufacturer specification for ESP32-2432S024R lists an ILI9341 TFT, native 240 × 320; the fitted controller has not yet been independently read on this unit.
- Touch: XPT2046 resistive touch controller detected.
- I²C scan: no I²C peripherals detected.
- Onboard RGB: GPIO4, GPIO16 and GPIO17 were individually driven in a diagnostic test; no visual pass/fail or PWM result was recorded, so application output remains disabled.
- microSD: SDHC mount and a test-file write/read verification passed on 2026-12-20 (14,911 MB reported) with CS=GPIO5, MOSI=GPIO23, MISO=GPIO19 and SCK=GPIO18; sustained-write and recovery behavior remain unverified.

These observations and the cited model specification establish only the listed facts. They do not establish the fitted TFT identity on this individual unit, TFT control pins, touch calibration, SD/display bus coexistence, external LED driver compatibility, or power-system safety.

## Differences from the preliminary master specification

| Topic | Preliminary concept | Current verified status | Engineering rule |
|---|---|---|---|
| MCU board | ESP32 DevKit V1 | ESP32-2432S024R HW-950 CYD | Do not use DevKit pinout assumptions. |
| Display | Separate ST7789 square TFT | Manufacturer specification for ESP32-2432S024R lists ILI9341, native 240 × 320; physical driver initialization and final pin map remain unverified | Use landscape rotation in UI logic; keep physical driver disabled until pins and initialization are verified. |
| Touch | Not specified | XPT2046 detected | Controller detection is not calibration or working UI proof. |
| SD storage | Not specified | Integrated SDHC slot mounted and a test-file write/read verified on tested SPI pins | Do not enable application archive writes until recovery and coexistence tests pass. |
| RGB | 12 external RGB LEDs; preliminary GPIO16/17/18 | Diagnostic drive on GPIO4/16/17 recorded, but visual channel confirmation and PWM behavior are not established | Keep application outputs disabled; no external LED load may be connected directly to GPIO outputs. |
| Potentiometer | External 10 kΩ potentiometer on GPIO34 | No verified external potentiometer installation | Do not describe GPIO34 as a user input until its actual source is confirmed. |
| Power | 18650, charger/power-path and 5 V boost concept | Exact power-path, thermal and simultaneous charge/load behavior unverified | No battery or charging safety claim until measured. |
| Enclosure / optics | Preliminary acrylic and diffuser dimensions | Conceptual only | Confirm tolerances against the actual board, connectors and fabricated parts. |

## SPI sharing caution

The successful SD test used GPIO18/19/23 for SCK/MISO/MOSI and GPIO5 for SD CS. The preliminary separate-TFT concept also lists GPIO18/23/5 for SCLK/MOSI/CS. Shared SPI signals can be valid only with verified bus topology, independent chip-select behavior, correct inactive levels, and compatible drivers. The manufacturer specifies an ILI9341 TFT, but the exact CYD TFT wiring and chip-select behavior have not yet been confirmed, so simultaneous TFT and SD initialization is not approved.

## Firmware policy until hardware closure

- Keep display, touch hardware initialization and RGB GPIO output disabled.
- Keep SD adapter integration out of the runtime boot path until a board-specific bus plan and non-destructive recovery tests exist.
- Keep the current LittleFS archive as the active application storage path until an explicit migration plan is tested.
- Never auto-format LittleFS or SD on mount failure.
- Do not connect the external RGB array directly to ESP32 GPIOs. Use a reviewed transistor/MOSFET driver, calculated current limiting, common-ground strategy and verified supply margins.
- Do not enable battery charging while operating the load until the actual power-path module and thermal behavior are verified.

## Release acceptance evidence still needed

- [ ] Verify the fitted TFT matches the manufacturer's ILI9341 specification and obtain/review a revision-specific schematic.
- [ ] Verify TFT SPI/control pins and touch CS/IRQ pins on the physical board.
- [ ] Record XPT2046 calibration bounds, rotation and pressure threshold.
- [ ] Verify SD and TFT coexistence with separate chip selects and no bus contention.
- [ ] Run non-destructive SD read/write, interrupted-write and recovery tests on the installed card.
- [ ] Decide whether SD supplements or replaces LittleFS; document migration, retention and recovery before changing runtime storage.
- [ ] Review external RGB driver circuit and verify current/thermal limits.
- [ ] Verify battery protection, charger power-path, boost output and simultaneous charge/load thermal behavior.

**Status:** The master specification remains a preliminary concept document. This reconciliation is documentation only and does not authorize wiring, firmware activation, storage migration, or hardware operation.
