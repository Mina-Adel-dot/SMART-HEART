# SMART HEART — ESP32-2432S024R / HW-950 Board Baseline

**Status:** Evidence-based board baseline; not a fabrication release.  
**Target:** ESP32-2432S024R (CYD), HW-950, ESP32-D0WD-V3 revision 3.1.  
**Purpose:** Replace the obsolete Rev 1.0 conceptual board assumptions with a safe reference for the hardware actually used by the current firmware.

## 1. Board identity and known capabilities

| Item | Current target / evidence |
|---|---|
| MCU module | ESP32-D0WD-V3 rev 3.1 |
| Board | ESP32-2432S024R / HW-950 |
| Flash | 4 MB |
| PSRAM | 0 |
| Display | 2.4-inch class ILI9341 TFT, 320×240, landscape |
| Touch | XPT2046 resistive touch controller (R variant board) |
| Onboard RGB | Active-low channels: GPIO4, GPIO16, GPIO17 |
| Light sensor | LDR input: GPIO34 |
| microSD | Integrated rear slot; SDHC card detected previously |
| microSD SPI | CS GPIO5, MOSI GPIO23, MISO GPIO19, SCK GPIO18 |
| I²C | No I²C peripheral was identified on the current board baseline |

The microSD card used during prior checks was a 16 GB Hikvision C1. Firmware logs previously reported successful SD mount and SDHC card type. This does not prove long-duration reliability or interrupted-write recovery.

## 2. Firmware display and navigation contract

- Logical display surface: 320×240 pixels, landscape.
- Header region: 32 pixels.
- Bottom navigation region: y=192, height=48.
- Touch controller: XPT2046; touch calibration is stored and validated by firmware.
- The UI is designed around touch-only operation. Do not add a keyboard or free-text requirement to the recipient flow without an explicit product decision.

The above is the software layout contract. It is not a mechanical drawing or proof of bezel/cutout dimensions.

## 3. Known GPIO and bus assignments

| Function | GPIO / interface | Status |
|---|---|---|
| Onboard red indicator | GPIO4 | Active-low |
| Onboard green indicator | GPIO16 | Active-low |
| Onboard blue indicator | GPIO17 | Active-low |
| LDR ADC input | GPIO34 | Input-only ADC pin |
| microSD chip select | GPIO5 | Previously mounted/detected |
| SPI MOSI | GPIO23 | microSD bus |
| SPI MISO | GPIO19 | microSD bus |
| SPI SCK | GPIO18 | microSD bus |
| Touch controller | XPT2046 | Resistive touch; board-specific adapter integrated |

Do not infer display CS/DC/RST assignments, backlight control, external RGB wiring, or unused header pin availability from this table. Confirm each against the exact board revision and source adapter before connecting external hardware.

## 4. Storage behavior

- microSD is the preferred durable message/photo archive.
- LittleFS is retained as a non-destructive fallback and migration source.
- Migration is allowed only after read/verification; a failed SD read must not trigger format or destructive overwrite.
- Existing photos and messages must be preserved during recovery.
- A successful mount is not equivalent to archive-integrity or power-loss acceptance.

## 5. Power and enclosure — intentionally unapproved

The current board baseline does not establish a validated battery, charger, power-path, boost converter, current budget, thermal envelope, or enclosure design. These must be measured and specified before a battery-powered fabrication release.

Do not carry over the Rev 1.0 BOM's 18650 holder, charger/boost module, ESP32 DevKit V1 headers, ST7789 display, rotary potentiometer, 12 discrete RGB LEDs, transistor drivers, or single-sided PCB as if they were present on this CYD assembly.

The Rev 1.0 dimensions (180×200×65 mm), acrylic panel geometry, diffuser dimensions, PETG support frame, and M3 stack-up are preliminary conceptual targets only. They are not validated dimensions for the current device.

## 6. Security and provisioning boundary

- Current PlatformIO target is the generic `esp32dev` environment.
- The current default build does not enable NVS encryption and does not define the required `nvs_keys` partition.
- The encrypted-NVS connection store must refuse `ProtectedReady` unless the protected prerequisites are already verified.
- Do not activate Flash Encryption, Secure Boot, eFuse settings, or a new partition table on the physical board based only on this document.
- A board-specific recovery image, flash backup, serial/download-mode recovery procedure, and SD archive preservation plan must be reviewed before any irreversible operation.

## 7. Required physical acceptance before fabrication/release

- [ ] Confirm exact board revision and all display/touch/SD pin assignments from board markings and adapter code.
- [ ] Verify display rotation, touch calibration, touch debounce, and all navigation hit targets.
- [ ] Verify active-low RGB behavior and the gentle incoming-message cue under quiet-hours settings.
- [ ] Verify LDR readings and ambient-light policy.
- [ ] Verify SD + display + touch SPI coexistence under sustained operation.
- [ ] Verify photo receive, durable write, checksum/readback, gallery browsing, and preservation of existing photos.
- [ ] Simulate interrupted writes and power loss; verify recovery without formatting or destructive overwrite.
- [ ] Measure USB input, board current, regulator temperatures, and startup brownout behavior.
- [ ] If battery operation is required, select and validate a protected cell, charger with real power-path support, regulator/boost, fuse/protection, thermal limits, and runtime budget.
- [ ] Complete enclosure CAD and mechanical fit checks from measurements of the actual board, connectors, SD access, and display opening.
- [ ] Review the security/root-of-trust and recovery plan before any secure-boot or flash-encryption action.

## 8. Relationship to the old Master Engineering Specification

The supplied Rev 1.0 file is retained as historical concept documentation. It describes a different architecture (ESP32 DevKit V1 + ST7789 + rotary input + 12 discrete RGB LEDs). It must not be used as the current CYD wiring, PCB, BOM, power, or enclosure authority. A new consolidated Master Engineering Specification should supersede it only after the outstanding physical measurements and power/enclosure decisions are complete.
