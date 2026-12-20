# CYD HW-950 Board Profile Verification

## Known device facts

- Board identified by project owner as ESP32-2432S024R / CYD HW-950.
- ESP32-D0WD-V3 revision 3.1, 4 MB flash, no PSRAM.
- XPT2046 resistive touch controller detected.
- Landscape UI is mandatory: logical viewport 320 × 240.
- Onboard RGB pins 4/16/17 were individually tested; outputs are active-low.
- LDR on GPIO34 was observed near zero in the prior probe; BOOT GPIO0 idles high.
- Wi-Fi scan and Bluetooth Classic tests passed.

## Published S024R reference mapping (candidate, not yet board-verified)

| Function | Reference GPIO | Verification state |
|---|---:|---|
| TFT MOSI | 13 | Candidate; not probed in this firmware |
| TFT MISO | 12 | Candidate; shared with XPT2046 |
| TFT SCLK | 14 | Candidate; shared with XPT2046 |
| TFT CS | 15 | Candidate |
| TFT DC | 2 | Candidate |
| TFT backlight | 27 | Candidate; do not enable until confirmed |
| XPT2046 CS | 33 | Candidate |
| XPT2046 IRQ | 36 | Candidate; input-only |
| RGB R/G/B | 4/16/17 | Output pins tested; channel mapping still must remain board-verified |
| LDR | 34 | Input pin tested |

Reference documentation for the 2.4-inch S024R family lists the ILI9341 SPI panel and the shared SPI/XPT2046 mapping. Other HW-950 listings and community projects report different display controllers, so the TFT controller must be identified on the physical unit before selecting a driver. The model string alone is not enough to authorize a driver.

## Unresolved before display/touch integration

- Confirm the TFT controller by a read-only controller-ID probe or a clear PCB/module marking.
- Confirm display orientation, RGB/BGR order, inversion, reset wiring, and backlight polarity.
- Confirm XPT2046 raw coordinate extrema and IRQ behavior on all four corners, then persist calibration.
- Confirm that touch reads do not interfere with TFT transactions on the shared SPI bus.
- Confirm SD slot CS and SPI mapping from the exact board revision before mounting or writing to the card.

## Safety

Do not initialize an unverified TFT driver or toggle candidate pins from the production runtime. Do not format the SD card automatically. A hardware probe must be a separately reviewed diagnostic build; uploading it still requires explicit owner approval.

## Reference sources

- https://esp32s.com/wiki/cyd-24-esp32/ — S024R reference board, display and touch mapping, variant caveats.
- https://www.displayengineer.com/compatible/esp32-2432s024 — pinout comparison and controller-variant warnings.
- https://www.espboards.dev/esp32/cyd-esp32-2432s024/ — GPIO usage and onboard peripherals.