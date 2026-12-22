# Local SMART HEART Workstation and Board Checklist

This checklist separates work that can be completed safely on the owner's Windows PC from operations that need explicit approval or physical board verification. It is intentionally read-only with respect to the ESP32: **do not flash, erase, repartition, format, or enable eFuses.**

## A. Workstation software validation (no board required)

Open PowerShell in the repository root:

```powershell
git status --short
git rev-parse --short HEAD
git pull --ff-only origin main

Set-Location .\firmware
pio --version
pio run -e esp32dev
```

The PlatformIO command above is compile-only. It does not upload firmware.

Run native firmware tests:

```powershell
cmake --version
cmake -S .\tests -B .\tests\build
cmake --build .\tests\build --config Release
ctest --test-dir .\tests\build -C Release --output-on-failure
```

If CMake or a C++ compiler is missing, install a free supported toolchain (Visual Studio Build Tools C++ workload or MinGW-w64) and CMake. Do not download random prebuilt binaries from unofficial sites.

## B. Identify the connected board (read-only)

Connect the CYD board using a known data-capable USB-C cable. Do not press BOOT or RESET repeatedly and do not start an upload.

List serial ports:

```powershell
Get-CimInstance Win32_SerialPort |
  Select-Object DeviceID, Name, PNPDeviceID |
  Format-Table -AutoSize

pio device list
```

If the port is COM9, confirm it is the expected ESP32 USB serial interface by checking its Windows device name and unplug/replug behavior. A port number alone is not proof of board identity.

Capture the current boot log at 115200 baud, if a serial monitor is available:

```powershell
pio device monitor --port COM9 --baud 115200
```

Exit the monitor with Ctrl+C. This only reads serial output; do not send commands to the board.

Expected current firmware messages include:
- SMART HEART firmware booting
- Board profile: ESP32-2432S024 CYD; hardware outputs pending verification
- Message archive / quick-action outbox initialization status
- Cloud protocol dispatcher waiting for provisioned device identity (unless a valid identity is already present)
- Touch calibration status: either a validated NVS record was restored or four-point setup is required
- Network session remains fail-closed until secure Wi-Fi/device credentials and CA provisioning are implemented
- CYD display/touch adapter initialization attempted; physical panel and touch behavior remain unverified
- RGB output drives only the onboard active-low indicator; the external 12-LED array remains separate

If the log differs, save the complete text, including startup errors. Do not erase NVS or LittleFS to make the messages disappear.

## C. Board identification evidence

Collect the following without probing or driving GPIO pins:

1. Clear, well-lit photos of the front and back of the PCB, showing all printed board markings.
2. A close-up of the display flex/PCB markings if visible without disassembly.
3. The Windows serial-port device name and PNPDeviceID.
4. The complete serial boot log at 115200 baud.
5. Whether the display backlight is visibly on after normal USB power-up, without assuming that a blank screen means a specific controller.
6. Confirm the physical orientation is landscape.

Do not remove shielding, solder, short pins, or connect external voltage to candidate GPIOs. Do not use a guessed ILI9341/ST7789 driver to identify the panel.

## D. SD card preparation

If the SD card has arrived, keep it unformatted and do not insert it until its existing contents and intended use are understood. Photograph the card label/capacity and note whether it contains data that must be preserved. The exact SD slot CS/SPI mapping remains unverified; insertion alone does not authorize a format or write test.

## E. Information to return for the next integration pass

Paste the output of:
- `git rev-parse --short HEAD`
- `pio run -e esp32dev` (success or the full first compiler error)
- `ctest --test-dir .\tests -C Release --output-on-failure`
- `Get-CimInstance Win32_SerialPort ...`
- Serial boot log at 115200 baud

Attach front/back board photos. Redact personal Windows paths if desired. Never paste Wi-Fi passwords, device credentials, API tokens, private keys, or Cloudflare secrets.

## F. Explicitly out of scope without owner approval

- `pio run -t upload`, esptool write/erase, or any firmware flash.
- NVS/LittleFS/SD formatting, erasure, repartitioning, or factory reset.
- Secure Boot / Flash Encryption / eFuse changes.
- Cloud production deployment or secret changes.
- Driving unverified display, touch, SD, or backlight pins.
