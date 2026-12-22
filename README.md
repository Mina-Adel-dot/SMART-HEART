# SMART HEART — A Connected Memory

A two-way connected desk companion combining a landscape touchscreen, ambient heart lighting, remote messages, private photo memories, and a synchronized personal archive.

## Current engineering status — 22 December 2026

**Release decision: NOT PRODUCTION-READY.** Source code exists for substantial Cloud Worker, owner dashboard, protocol, and ESP32 subsystems, but the connected runtime is not yet end-to-end operational. No production Cloud deployment or final firmware upload is claimed.

| Subsystem | Source status | Verified boundary / remaining work |
|---|---|---|
| Cloud Worker | Implemented source | Owner/device authorization, messages, reactions, Time Capsules, versioned configuration, Device Room WebSockets, private R2 photo upload, durable media command queue, and media ACK state handling. Remote D1/R2/Access setup and live authorization tests remain. |
| Owner dashboard | Implemented source | Device management, message composer/history, reactions, Time Capsules, Memory Timeline search/filters, lighting/configuration, Device Health, private photo upload/gallery/preview. Browser acceptance against the deployed Worker remains. |
| Media delivery to screen | **NOT END-TO-END** | Firmware media transfer and SD storage classes exist, but the dispatcher does not handle `command.media`; there is no device-side media ACK path or connected gallery UI integration. |
| Firmware protocol/core | Implemented source | Message persistence/ACK handling, durable quick-action outbox, configuration parsing/application, touch/display models and hardware adapters exist. |
| Firmware networking | **BLOCKED** | Wi-Fi and WSS startup remain disabled. There is no concrete protected credential store or approved persistent provisioning path for Wi-Fi credentials, device token, endpoint, and CA trust. |
| Lighting synchronization | Partial source | Firmware can apply persisted device configuration and drive the onboard RGB indicator. Bidirectional live synchronization requires the connected network runtime and physical acceptance tests. |
| Device display/touch | Hardware pending | CYD adapters exist, but board pin map, panel, touch calibration, and physical behavior require validation. |
| microSD | Partial hardware/source | The integrated SD slot was previously mounted and identified as SDHC on this board. Message archive runtime and photo gallery integration still require final storage and power-loss testing. |
| Secure OTA | Not implemented | Signed image/manifest verification, authorization, rollback, and recovery remain required. |
| Cloud deployment | Not deployed | D1 ID/migrations, private R2 bucket, Access AUD/domain, Worker secrets, owner bootstrap, and live tests require the owner's Cloudflare account. |

## Current board baseline

The current hardware baseline is the **ESP32-2432S024R HW-950 CYD**, ESP32-D0WD-V3 rev 3.1, 4 MB flash, no PSRAM, ILI9341-style display adapter, and XPT2046 resistive touch. The integrated microSD slot was successfully tested using SPI CS=GPIO5, MOSI=GPIO23, MISO=GPIO19, SCK=GPIO18 and identified as SDHC. Onboard RGB channels were observed active-low on GPIO4/16/17; LDR input is GPIO34.

The uploaded Revision 1.0 project spec describes an earlier ESP32 DevKit V1 / ST7789 / potentiometer concept. It is historical reference and must not override the current CYD hardware baseline.

## Product capabilities and implementation boundaries

- Owner-authored messages and fixed device quick actions: cloud/dashboard/core source exists; end-to-end delivery requires secure provisioning and a live device session.
- Remote lighting settings: dashboard and firmware configuration handling exist; live two-way state synchronization is not verified.
- Photo memories: private upload, owner preview, device-only download endpoint, durable command queue, and ACK-state infrastructure exist cloud-side. Physical screen delivery, SD gallery browsing, and ACK emission are not yet integrated.
- Local message archive: SD hardware was tested, but the current runtime archive wrapper still uses a fallback strategy and needs sustained hardware/power-loss validation.
- Privacy PIN/Secret Messages and secure OTA: incomplete. A PIN preview preference is not encryption.
- No public unauthenticated access to private memories is intended. The owner dashboard should remain protected by single-owner Cloudflare Access; device endpoints use per-device credentials.

## Security and release constraints

- Do not hardcode credentials, commit secrets, print secrets to Serial, or store long-lived device secrets in ordinary unencrypted NVS.
- Do not enable Flash Encryption, Secure Boot, eFuses, repartition flash, erase storage, or format the SD card as an unattended step. These operations require an explicit approval and a board-specific recovery plan.
- Keep the Cloud R2 bucket private. Never expose public object URLs for personal photos.
- Do not treat a source implementation, compile, or CI job as proof of physical-device operation or public deployment.
- Do not upload the final display-enabled firmware until secure provisioning, Cloud setup, build validation, and physical peripheral tests are complete.

## Release gates

1. Implement and review protected device credential storage and an approved provisioning/reset/recovery flow.
2. Integrate Wi-Fi, TLS WebSocket, reconnect, configuration synchronization, and device telemetry.
3. Integrate media command parsing, authenticated HTTPS transfer, SHA-256 verification, non-overwriting SD gallery storage, image browsing/rendering, and monotonic media ACKs.
4. Complete live message, quick-action, lighting, and status synchronization tests in both directions.
5. Configure Cloudflare D1, private R2, Access policies, Worker secrets, owner bootstrap, and device provisioning.
6. Obtain successful current CI/typecheck/tests/firmware compile and complete physical board acceptance.
7. Perform the final firmware upload only after explicit owner approval.

The project is complete only when implementation, tests, evidence, deployment, and physical acceptance all pass—not when the source files merely exist.
