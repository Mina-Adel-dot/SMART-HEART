# ESP32 Firmware

**Status:** Native core tests and the CYD display/touch/onboard-RGB adapters are integrated into the application runtime. The runtime selects the microSD two-slot message archive when the card mounts and retains LittleFS as a non-destructive fallback/migration source. A bounded HTTPS media downloader and SD file store exist, and the protocol dispatcher now validates `command.media` and supports an injected media handler. The production runtime does not yet inject that handler or activate Wi-Fi/WSS because protected device credentials and secure provisioning are not implemented. Secure OTA and physical hardware acceptance remain gated. See [current engineering status](../docs/implementation/CURRENT-STATUS-2026-12-22.md).

Target baseline: ESP32-2432S024 CYD / HW-950, **landscape 320×240 logical display**, 4 MB flash, no external PSRAM. The PlatformIO environment currently uses the generic `esp32dev` target for compile validation; this does not prove the exact board profile or peripherals.

## Implemented software

- Protocol-v1 message validation, bounded message archive, duplicate detection, and delivery/read lifecycle.
- Binary message codec (SHM1) and archive snapshot codec (SHAR), strict bounds, CRC32 integrity checks, and corruption/truncation rejection.
- Two-slot LittleFS archive adapter with generation counters, staged write/read-back verification, fallback to newest valid slot, and no format-on-mount-failure behavior.
- Device configuration manager with schema validation, monotonic versions, fixed-size CRC-checked Preferences persistence, and protocol configuration ACK after durable storage.
- Bounded quick-action queue and durable outbox with stable event IDs, catalog-v1 validation, CRC32-protected snapshots, and persistence-before-success.
- Quick-action runtime coordinator: UI event → trusted metadata → durable outbox → authenticated dispatch attempt → strict matching Cloud acceptance before queue removal.
- Metadata-unavailable actions are retained; retries are rate-limited and reconnect can retry immediately.
- Runtime composition in `main.cpp` connects the UI session, quick-action queue/outbox, WebSocket event callback, protocol dispatcher, incoming message handler, configuration manager, and persistent message store.
- Incoming owner messages are ACKed only after durable, idempotent storage succeeds. Failed persistence does not produce an acceptance ACK.
- ESP32 WebSocket adapter uses CA-verified WSS, Bearer authorization, bounded text frames, heartbeat, and reconnect support.
- Hardware-independent RGB lighting effects and a non-blocking lighting controller.
- Hardware-independent landscape UI model, renderer, screen view models, coordinate mapping, and debounced navigation logic.
- Native tests cover message validation/codecs, archive recovery, lighting, UI geometry/rendering/touch mapping, quick-action queue/outbox/runtime coordination, and connection configuration.

## Runtime activation boundary

The protocol dispatcher and inbound frame routing are composed when a valid provisioned device identity is available. **The network session is not active:** the current runtime intentionally does not call `WiFi.begin` or `Esp32WebSocketTransport.begin`.

The following must be implemented and reviewed before network activation:

- Secure provisioning and protected-at-rest storage for Wi-Fi credentials and the Cloud-issued device bearer credential.
- Integrity-protected Cloud endpoint and CA trust anchor.
- Credential rotation and reset/recovery behavior with no unintended archive erasure.
- Runtime tests for provisioning corruption, reconnect, rotation, and failure-closed behavior.

Do not hardcode secrets, put them in PlatformIO build flags, log them, or store long-lived credentials in ordinary unencrypted Preferences NVS. Do not enable eFuse security settings or flash encryption without an owner-approved, board-specific recovery plan.

## Hardware integration boundary

The platform-independent UI is landscape-first at 320×240. `main.cpp` initializes the ILI9341/XPT2046 adapter, requires four-point touch calibration when no valid CRC-protected record exists, and drives only the onboard active-low RGB indicator. The candidate pin map/controller/backlight/IRQ and touch pressure threshold still require physical validation before the final display-enabled upload. The microSD archive adapter mounts the card on its separate VSPI bus (CS5/MOSI23/MISO19/SCK18) with format-on-failure disabled; runtime selection and sustained/power-loss/display coexistence still require physical acceptance.

Known observations on this physical board: ESP32-D0WD-V3 rev 3.1, 4 MB flash, no PSRAM, XPT2046 resistive touch, RGB channels observed active-low on GPIO4/16/17, LDR input on GPIO34, and successful prior Wi-Fi scan/Bluetooth Classic probes. These observations do not establish the display controller or a complete pin map.

The current runtime prefers the microSD two-slot message archive and falls back to LittleFS without formatting or clearing either store. The separate SD media writer uses temporary files, bounded chunks, SHA-256 verification, read-back verification, and rename-on-commit; it never mounts or formats the card itself. `Esp32MediaTransfer` performs CA-verified HTTPS downloads with redirects disabled and verifies the stored image before display. `DeviceProtocolDispatcher` now strictly validates Cloud `command.media` frames and can invoke an injected `IDeviceMediaCommandHandler`, then send a `media.ack`. The runtime currently leaves that handler unset, so media commands remain deferred and Cloud can replay them; this is intentional until protected connection storage and the secure runtime adapter are complete. Sustained/power-loss/SD-display coexistence tests remain pending. Secure OTA is not implemented.

See:
- [Runtime integration](docs/RUNTIME-INTEGRATION.md)
- [Provisioning security gate](docs/PROVISIONING-SECURITY.md)
- [CYD board profile verification](docs/BOARD-PROFILE-VERIFICATION.md)
- [Safe local workstation and board checklist](docs/LOCAL-DEVICE-CHECKLIST.md)
- [Device landscape UI specification](../docs/ui/DEVICE-LANDSCAPE-UI.md)

## Build and test locally (PowerShell)

From the repository root:

```powershell
Set-Location .\firmware
pio run -e esp32dev
```

This command **builds only**; it does not upload to the board.

Run native core tests:

```powershell
cmake -S .\tests -B .\tests\build
cmake --build .\tests\build
ctest --test-dir .\tests\build --output-on-failure
```

The test build directory is local and can be deleted/recreated. Do not run `pio run -t upload` as part of validation without explicit approval.

## Safe local board checks

Until the exact TFT and SD pins are verified, safe work is limited to read-only identification and observation:

- Confirm the exact PCB/module marking and photograph both sides clearly.
- Record the display controller marking if visible; do not run a guessed driver.
- With the board powered normally, confirm USB serial enumeration and capture boot logs at 115200 baud.
- Do not format, repartition, or write to the planned SD card.
- Do not probe GPIO12/15/0 or candidate SPI pins with output mode; these may affect boot or connected peripherals.
- Do not flash firmware, enable eFuses, erase flash, or change partition layout without explicit approval.

## Product roadmap status

Approved capabilities include Interactive Inbox, Memory Timeline, Custom Lighting Studio, Time Capsules, Message Reactions, Privacy PIN / Secret Messages, Device Health Center, Ambient Mode + Quiet Hours, two-way communication, remote device management, secure OTA, and SD-backed archive. Approval is not implementation: use the implementation boundaries above and the project root README for current status.
