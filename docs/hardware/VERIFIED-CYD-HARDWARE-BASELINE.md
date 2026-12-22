# SMART HEART — Verified Hardware Baseline

**Status:** Engineering baseline; not a frozen production pinout  
**Target board:** ESP32-2432S024R, HW-950 / CYD  
**UI orientation:** Landscape, 320 × 240 logical pixels

This document records observations from the actual development board. It supersedes conflicting preliminary assumptions in the original concept specification for board selection and software integration. It does not certify electrical safety or authorize wiring changes.

## 1. Confirmed board observations

| Item | Observed state | Engineering implication |
|---|---|---|
| Board | ESP32-2432S024R, HW-950 CYD | Do not substitute the earlier ESP32 DevKit V1 assumption without a deliberate hardware revision. |
| MCU | ESP32-D0WD-V3, revision 3.1 | Use the generic ESP32 build profile until the exact board definition is validated. |
| Flash | 4 MB detected | Partition layout must be designed against this limit; OTA and local archive sizing remain open. |
| PSRAM | Not detected (0) | Avoid full-screen framebuffer assumptions and large in-memory media buffers. |
| Display | GUITION's ESP32-2432S024R manufacturer specification lists an ILI9341 TFT at native 240 × 320; the fitted controller has not yet been independently read on this unit | Use a 90° landscape rotation for the 320 × 240 logical UI, but keep hardware initialization disabled until the exact pin map and driver setup are verified. |
| Touch controller | XPT2046 detected | Touch sampling/calibration must be implemented separately from display drawing. |
| Onboard RGB indicator | Active-low outputs on GPIO 4, 16 and 17 were individually driven in a diagnostic test; visual pass/fail and PWM behavior were not recorded | Do not enable these outputs in application firmware until visual channel mapping, PWM behavior and board conflicts are verified. |
| LDR input | GPIO 34 tested; observed near-zero readings | No ambient-light feature is approved; do not rely on this input. |
| BOOT input | GPIO 0 observed idle-high | Preserve boot-strapping behavior; do not assign it casually. |
| Connectivity | Wi-Fi scan and Bluetooth Classic tests passed | Radio hardware was observed working; production provisioning and authenticated cloud runtime are still incomplete. |
| I²C scan | No I²C peripherals detected during test | Do not assume an I²C touch or display controller. |

### microSD slot test (separately verified)

The integrated microSD slot was tested on the actual board using:

| Signal | GPIO |
|---|---:|
| CS | 5 |
| MOSI | 23 |
| MISO | 19 |
| SCK | 18 |

The test on 2026-12-20 reported **SD MOUNT: OK**, card type **3 (SDHC)**, approximately **14,911 MB** capacity, and a test-file write/read verification **PASSED**. This establishes a successful mount and one verified write/read test in that test configuration. It does not establish sustained write reliability, interrupted-write or power-loss recovery, application-level archive integration, or simultaneous display/SD SPI operation.


### Candidate display/touch wiring — software profile only

The separate CYD diagnostic probe and the isolated production adapter compile against this candidate profile for the ESP32-2432S024R R/resistive variant:

| Signal | Candidate GPIO |
|---|---:|
| TFT MOSI / MISO / SCK | 13 / 12 / 14 |
| TFT CS / DC | 15 / 2 |
| TFT backlight | 27 (active-high assumption) |
| XPT2046 CS / IRQ | 33 / 36 |
| Shared display/touch bus | HSPI |

This is a **candidate software profile**, not a physically verified pinout. The adapter is compiled but is not initialized by the main firmware. The profile must not be enabled on another CYD suffix/revision. SD remains on its separately tested VSPI wiring (CS=5, MOSI=23, MISO=19, SCK=18); simultaneous SD/display operation is untested.

## 2. Unknowns that must remain unassigned

- Physical confirmation that the fitted TFT matches the manufacturer's ILI9341 specification, plus final driver/library configuration.
- Physical confirmation of the candidate display/touch pin map below; no final pinout is frozen.
- XPT2046 raw calibration bounds, pressure threshold, rotation transform and edge behavior.
- Whether the board's onboard RGB indicator pins are electrically suitable for any external LED load (do not connect the external LED array directly).
- Battery charger/power-path topology, boost converter capability, thermal limits and simultaneous charge/load behavior.
- SD card-detect behavior, supported card capacity, sustained read/write reliability and power-loss recovery on the installed card.
- Final GPIO allocation after a board-specific schematic and continuity review.

No GPIO map should be frozen until these items are checked against the exact board and, where appropriate, measured physically.

## 3. Reconciliation with the preliminary concept specification

The original concept document describes an ESP32 DevKit V1, a separate 1.3-inch ST7789 display, a potentiometer, and a discrete 12 × RGB LED array. Those are preliminary design ideas, not verified properties of the current CYD board.

In particular:
- The current board already has an integrated landscape touchscreen; do not design a second display path by default.
- The onboard RGB indicator on GPIO 4/16/17 is distinct from the proposed external heart LED array and its transistor/current-limiting network.
- GPIO 18 was proposed both as TFT SPI clock and as an RGB channel in the preliminary pin table. That conflict must be resolved before any schematic or PCB freeze.
- GPIO 34 was previously proposed for a potentiometer, but the observed LDR test also used GPIO 34. Do not assume either function is available until the actual board wiring is understood.
- The preliminary power-path requirement remains valid as a requirement, but the installed charging/power circuitry must be identified and tested rather than inferred from the concept BOM.

## 4. Software integration policy

1. Keep UI layout, touch coordinate transformation, navigation and rendering platform-independent.
2. Supply touch calibration values only from a repeatable physical calibration procedure.
3. Keep all display/touch/LED/SD hardware behind narrow adapters.
4. Do not enable external RGB outputs until the driver circuit, current limits, polarity and GPIO mapping are verified.
5. Do not format storage automatically after a mount or integrity failure.
6. Do not flash experimental firmware or perform destructive storage tests without explicit owner approval.
7. Preserve the zero-cost toolchain and production-intended security/reliability requirements.

## 5. Required physical verification before hardware release

- [ ] Photograph and identify the exact board revision and component markings.
- [ ] Cross-check the fitted panel against the manufacturer's ILI9341 / 240 × 320 specification and verify initialization with a controlled test.
- [ ] Verify all display and touch pins with a board-specific schematic/continuity checks.
- [ ] Calibrate all four touch corners in landscape and record raw bounds, pressure threshold and rotation.
- [ ] Verify backlight control and display behavior without blocking the main loop.
- [ ] Review external RGB driver schematic, per-channel resistor values, current and thermal margins before connection.
- [ ] Verify battery protection, charger power-path, boost regulation, load current and temperature.
- [x] Confirm the integrated microSD slot mounts using CS=GPIO5, MOSI=GPIO23, MISO=GPIO19, SCK=GPIO18 (SDHC observed).
- [x] Confirm a test file can be written and read back on the installed SDHC card (single verification run; not a sustained or recovery test).
- [ ] Test sustained SD read/write, interrupted-write recovery and application archive integration.
- [ ] Verify SD and display SPI coexistence on the actual board.
- [ ] Record test firmware commit, board revision, wiring revision and measured results.

**Release status:** SOFTWARE BUILD BASELINE ONLY. The firmware may compile for generic ESP32, but the integrated display, touch, external lighting, power system and SD archive are not certified as a working physical product.
