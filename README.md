# SMART HEART — A Connected Memory

A two-way connected desk companion combining a landscape touchscreen, ambient heart lighting, remote messages, private photo memories, and a synchronized personal archive.

## Current engineering status — 29 December 2026

**Release decision: NOT PRODUCTION-READY.** Source code exists for substantial Cloud Worker, owner dashboard, protocol, and ESP32 subsystems, but the connected runtime is not yet end-to-end operational. See the [29 December engineering status and release gates](docs/implementation/CURRENT-STATUS-2026-12-29.md). No production deployment of this current feature branch or final firmware upload is claimed.

| Subsystem | Source status | Verified boundary / remaining work |
|---|---|---|
| Cloud Worker | Implemented source | Owner/device authorization, messages, reactions, Time Capsules, versioned configuration, Device Room WebSockets, private R2 photo upload, durable media command queue, and media ACK state handling. Remote D1/Worker secrets, private R2 bucket configuration, owner bootstrap/session setup, and live authorization tests remain. |
| Owner dashboard | Implemented source | Device management, message composer/history, reactions, Time Capsules, Memory Timeline search/filters, lighting/configuration, Device Health, private photo upload/gallery/preview. Browser acceptance against the deployed Worker remains. |
| Media delivery to screen | **PARTIAL — runtime handler wired conditionally** | `Esp32DeviceMediaCommandHandler` now bridges validated `command.media` to bounded HTTPS, SHA-256 verification, SD storage and image display; `main.cpp` only creates it when encrypted NVS credentials load and SD is mounted. A received image stays visible until touch dismissal. Cloud delivery/ACK and gallery browsing are not physically verified because secure network startup remains blocked. |
| Firmware protocol/core | Implemented source | Message persistence/ACK handling, durable quick-action outbox, configuration parsing/application, touch/display models and hardware adapters exist. |
| Firmware networking | **BLOCKED — encrypted store adapter added** | `Esp32EncryptedNvsDeviceConnectionStore` implements alternating, readback-verified NVS records, but only reports `ProtectedReady` when Flash Encryption release-mode checks and NVS encryption are already active. The current partition/build has no NVS key partition, and authenticated provisioning/reset/recovery plus a lifecycle verifier are still missing. Wi-Fi/WSS remains fail-closed. See [credential-storage boundary](docs/security/ESP32-DEVICE-CREDENTIAL-STORAGE.md). |
| Lighting synchronization | **PARTIAL — telemetry source added in PR #81** | Firmware reports the RGB PWM command values to the Worker when an authenticated WebSocket is connected and trusted UTC is available; the Worker validates/persists the report and the dashboard displays it. The firmware/Worker code commit passed all four CI workflows. This is not optical feedback, does not enable network startup, and is not end-to-end until secure provisioning and physical acceptance pass. |
| Device display/touch | Hardware pending | CYD adapters exist, but board pin map, panel, touch calibration, and physical behavior require validation. |
| microSD | Partial hardware/source | The integrated SD slot was previously mounted and identified as SDHC on this board. Message archive runtime and photo gallery integration still require final storage and power-loss testing. |
| Secure OTA | Not implemented | Signed image/manifest verification, authorization, rollback, and recovery remain required. |
| Cloud deployment | Not deployed | D1 migrations, Worker secrets, R2 bucket creation/binding, owner bootstrap/session setup, and live tests require the owner's Cloudflare account. |


## Latest CI evidence — 29 December 2026

The lighting telemetry code commit `2ff2a029fdbe5eb6e7a1aeab2902898e67db0f3e` passed all four GitHub Actions workflows. The R2 media-source commit also passed Cloud Worker Validation, Firmware Core Validation, and Firmware Native Core Tests. The latest PlatformIO build for the encrypted-NVS adapter and conditional media-handler wiring is still being validated.
- Firmware Core Validation — passed.
- Firmware Native Core Tests — passed.
- ESP32 PlatformIO Build — passed (compile only; no flash).
- Cloud Worker Validation — passed.

The change is proposed in [PR #81](https://github.com/Mina-Adel-dot/SMART-HEART/pull/81), which remains open and unmerged. CI success does not remove the secure-provisioning, cloud-account setup, or hardware acceptance gates.

## Current board baseline

The current hardware baseline is the **ESP32-2432S024R HW-950 CYD**, ESP32-D0WD-V3 rev 3.1, 4 MB flash, no PSRAM, ILI9341 display controller, and XPT2046 resistive touch. The integrated microSD slot was successfully tested using SPI CS=GPIO5, MOSI=GPIO23, MISO=GPIO19, SCK=GPIO18 and identified as SDHC. Onboard RGB channels were observed active-low on GPIO4/16/17; LDR input is GPIO34.

The uploaded Revision 1.0 project spec describes an earlier ESP32 DevKit V1 / ST7789 / potentiometer concept. It is historical reference and must not override the current CYD hardware baseline.

## Product capabilities and implementation boundaries

- Owner-authored messages and fixed device quick actions: cloud/dashboard/core source exists; end-to-end delivery requires secure provisioning and a live device session.
- Remote lighting settings: dashboard and firmware configuration handling exist. PR #81 adds a cloud/dashboard path for device-reported PWM output, but live two-way synchronization remains blocked by secure provisioning and physical acceptance.
- Photo memories: new uploads use private R2; legacy ImageKit reads remain for compatibility. The device media handler is conditionally wired to protected credentials and mounted SD, but cloud delivery/ACK, gallery browsing, and physical acceptance remain incomplete.
- Local message archive: SD hardware was tested, but the current runtime archive wrapper still uses a fallback strategy and needs sustained hardware/power-loss validation.
- Privacy PIN/Secret Messages and secure OTA: incomplete. A PIN preview preference is not encryption.
- No public unauthenticated access to private memories is intended. The owner dashboard uses the single-owner Worker password/session flow; Cloudflare Access identity is used for owner bootstrap. Device endpoints use per-device credentials.

## Security and release constraints

- Do not hardcode credentials, commit secrets, print secrets to Serial, or store long-lived device secrets in ordinary unencrypted NVS.
- Do not enable Flash Encryption, Secure Boot, eFuses, repartition flash, erase storage, or format the SD card as an unattended step. These operations require an explicit approval and a board-specific recovery plan.
- Keep the R2 bucket private; legacy ImageKit objects remain private and are read only during migration. Never expose public object URLs for personal photos.
- Do not treat a source implementation, compile, or CI job as proof of physical-device operation or public deployment.
- Do not upload the final display-enabled firmware until secure provisioning, Cloud setup, build validation, and physical peripheral tests are complete.

## Release gates

1. Complete the separate secure PlatformIO environment/NVS key partition, approved board-specific recovery plan, authenticated provisioning/reset/recovery transport, and lifecycle verification; the fail-closed encrypted-NVS adapter is present but not enabled.
2. Integrate Wi-Fi, TLS WebSocket, reconnect, configuration synchronization, and device telemetry.
3. Complete gallery browsing, image navigation, media retry/replay and monotonic ACK behavior; the bounded transfer and conditional runtime handler are now wired but cannot receive cloud commands until secure networking is enabled.
4. Complete live message, quick-action, lighting, and status synchronization tests in both directions.
5. Configure Cloudflare D1, Worker secrets, private R2 bucket binding, owner bootstrap/password sessions, and device provisioning.
6. Obtain successful current CI/typecheck/tests/firmware compile and complete physical board acceptance.
7. Perform the final firmware upload only after explicit owner approval.

The project is complete only when implementation, tests, evidence, deployment, and physical acceptance all pass—not when the source files merely exist.
