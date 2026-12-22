# SMART HEART — CYD Display / Touch Probe

**Purpose:** a temporary, non-product diagnostic for the ESP32-2432S024R resistive-touch board. It tests whether the integrated TFT can initialize and whether the XPT2046 returns raw touch samples. It does not modify the main firmware or application storage.

## Candidate board profile

This probe is intended only for the **ESP32-2432S024R (R = resistive XPT2046)** family. The model's manufacturer specification lists an ILI9341 240 × 320 TFT. Published S024R board definitions use the following candidate pin map:

| Signal | GPIO |
|---|---:|
| TFT MOSI | 13 |
| TFT MISO | 12 |
| TFT SCLK | 14 |
| TFT CS | 15 |
| TFT D/C | 2 |
| TFT backlight | 27 (active high) |
| XPT2046 CS | 33 |
| XPT2046 IRQ | 36 |
| SD CS / MOSI / SCLK / MISO | 5 / 23 / 18 / 19 |

The display and touch use HSPI (14/12/13); the microSD test uses the separate VSPI pins (18/19/23). The probe does not initialize the SD slot.

**Important:** these are reference pins, not an electrical measurement of this individual HW-950 board. The manufacturer specification and published board definitions are not a substitute for physical validation. Some batches may use a different TFT controller; if the board marking is not ESP32-2432S024R, or if the display stays blank, stop and do not switch drivers by guess.

## What it does

- Initializes an ILI9341 display at 24 MHz on the candidate HSPI pins.
- Enables the integrated backlight on GPIO27.
- Draws a color-bar test screen in 320 × 240 landscape orientation.
- Initializes XPT2046 on the same SPI bus and reports raw X/Y/pressure samples to Serial at 115200 baud.
- Does not apply touch calibration and does not navigate the product UI.

## What it deliberately does not do

- No Wi-Fi, WebSocket, Cloud Worker, credentials or device identity.
- The probe code does not mount LittleFS or SD, format storage, erase flash, or write application archives. The PlatformIO upload uses the same default ESP32 partition layout as the main firmware; do not use a full-chip erase.
- No onboard RGB or external LED output.
- No battery, charger or power-path test.
- No OTA and no production application behavior.

## Build

From this directory:

```powershell
pio run -e esp32dev
```

## Flash and capture

Only after confirming the physical board marking is ESP32-2432S024R:

```powershell
pio run -e esp32dev -t upload --upload-port COM10
pio device monitor --port COM10 --baud 115200
```

Replace COM10 if `pio device list` reports another port. Close other serial monitors before upload. PlatformIO writes the normal bootloader, default partition table and probe application; it does not run `erase_flash` or format the SD card.

Expected serial milestones:

- `DISPLAY INIT: OK`
- `TOUCH INIT: OK`
- `TOUCH raw | X: ... Y: ... Pressure: ...` when the panel is touched

If the screen is blank or the touch controller does not initialize, stop and preserve the log. Do not cycle through guessed display drivers or pin maps. Capture the board marking and report the result.

## Restore the main firmware

After capturing the display/touch results, return to the clean repository root and flash the main core firmware again:

\`\`\`powershell
Set-Location .\\firmware
pio run -e esp32dev -t upload --upload-port COM10
\`\`\`

This restores the current main firmware profile. It remains headless until the display adapter is validated and integrated; it does not turn on cloud connectivity or external LEDs.

## Calibration capture

After the display test succeeds, tap and record:

1. top-left corner
2. top-right corner
3. bottom-left corner
4. bottom-right corner
5. center

Record X, Y and pressure for each point. These measurements are required before enabling the production touch mapper. Do not copy raw calibration values from another board.

## References

- GUITION model specification: https://www.guition.com/ (ESP32-2432S024, ILI9341 / 240 × 320)
- S024 board reference and pinout: https://www.esp32s.com/wiki/cyd-24-esp32/
- Independent S024R pinout reference: https://github.com/EazyPhe/Guition-JC8048W550C-Battery-Control-UI-Test/blob/main/docs/Board_Pinouts.md
- Arduino_GFX: https://github.com/moononournation/Arduino_GFX
- XPT2046_Touchscreen: https://github.com/PaulStoffregen/XPT2046_Touchscreen
