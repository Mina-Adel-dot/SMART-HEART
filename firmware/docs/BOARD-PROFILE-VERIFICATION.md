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
| RGB R/G/B | 4/16/17 | Pins and active-low behavior visually tested on this unit |
| LDR | 34 | Input pin tested |

Reference documentation for the 2.4-inch S024R family lists the ILI9341 SPI panel and the shared SPI/XPT2046 mapping. Other HW-950 listings and community projects report different display controllers, so the TFT controller must be identified on the physical unit before selecting a driver. The model string alone is not enough to authorize a driver.

## Physical validation required before the final display-enabled upload

- Confirm the TFT controller by a read-only controller-ID probe or a clear PCB/module marking.
- Confirm display orientation, RGB/BGR order, inversion, reset wiring, and backlight polarity.
- Confirm XPT2046 raw coordinate extrema and IRQ behavior on all four corners, then persist calibration.
- Confirm that touch reads do not interfere with TFT transactions on the shared SPI bus.
- Confirm SD slot CS and SPI mapping from the exact board revision before mounting or writing to the card.

## Safety

The integrated firmware currently contains the candidate ILI9341/XPT2046 initialization path, but it has not been uploaded or physically validated on this board. Do not upload the display-enabled firmware until the exact controller/pinout and release gates are confirmed. Do not format the SD card automatically. Any diagnostic or production upload still requires explicit owner approval.

## Reference sources

- https://esp32s.com/wiki/cyd-24-esp32/ — S024R reference board, display and touch mapping, variant caveats.
- https://www.displayengineer.com/compatible/esp32-2432s024 — pinout comparison and controller-variant warnings.
- https://www.espboards.dev/esp32/cyd-esp32-2432s024/ — GPIO usage and onboard peripherals.