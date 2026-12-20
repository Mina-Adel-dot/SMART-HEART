# SMART HEART — A Connected Memory

A two-way connected desk companion combining a landscape touchscreen, ambient heart lighting, remote message delivery, and a synchronized personal memory archive.

## Current engineering status — 20 December 2026

The project has moved beyond the original repository-foundation stage. The current baseline is implemented across the Cloud Worker, owner web dashboard, protocol, and ESP32 firmware core. **Software validation is passing for the tested scopes; physical-device integration and production deployment are not yet complete.**

| Subsystem | Current state | Evidence / remaining boundary |
|---|---|---|
| Repository, protocol and CI | **SOFTWARE VERIFIED** | Versioned protocol and automated validation workflows are present. |
| Cloud Worker | **SOFTWARE VERIFIED (test scope)** | TypeScript typecheck and Worker tests pass, including device/owner WebSocket flows, quick-action acceptance, Time Capsules, and live reaction broadcasts. No production deployment is claimed. |
| Owner dashboard | **SOFTWARE VERIFIED (syntax scope)** | Owner authentication and message, quick-action, Time Capsule, reaction, and device-setting flows exist. Dashboard JavaScript syntax check passes. Advanced media, search/filtering, dedicated Lighting Studio, Device Health Center, PIN enrollment, and OTA UI remain incomplete. |
| Firmware core | **SOFTWARE VERIFIED (native test scope)** | Message archive lifecycle, configuration, durable quick-action outbox, protocol dispatcher, and runtime orchestration have native test coverage. |
| ESP32 firmware build | **SOFTWARE VERIFIED (compile scope)** | PlatformIO esp32dev compile passed in GitHub Actions. This is a compile-only check, not a flash or hardware test. |
| Firmware networking | **BLOCKED pending secure provisioning** | TLS transport and protocol routing are implemented, but Wi-Fi and Cloud socket startup remain intentionally disabled until a secure credential provider is implemented and reviewed. |
| Display, touch and RGB hardware | **HARDWARE PENDING** | Board-specific controller, wiring, touch calibration, and output pins require verification. Hardware adapters are not enabled in the runtime. |
| SD archive and media pipeline | **HARDWARE / SOFTWARE PENDING** | Local message archive currently uses LittleFS. SD mounting, media upload/download, chunked transfer, and media archive rendering are not yet integrated. |
| Secure OTA | **NOT IMPLEMENTED** | Signing, update authorization, rollback, and recovery design and tests remain required. |

## Current validated CI evidence

- [ESP32 PlatformIO Build](https://github.com/Mina-Adel-dot/SMART-HEART/actions/runs/50573666234) — successful compile; no upload.
- [Firmware Native Core Tests](https://github.com/Mina-Adel-dot/SMART-HEART/actions/runs/50573666274) — passed.
- [Firmware Core Validation](https://github.com/Mina-Adel-dot/SMART-HEART/actions/runs/50573666180) — passed.
- [Cloud Worker Validation](https://github.com/Mina-Adel-dot/SMART-HEART/actions/runs/50573820715) — mock-device syntax, Worker typecheck/tests, and dashboard syntax all passed.

The firmware and native test runs above validate commit 0b104058a05b71cc557f7a4e95937bc89336529b; the Cloud Worker run validates the current latest commit f9f5a84b721ebe06f79187ac2d511792eba3d67e. The later commit only added the live reaction broadcast test, not firmware changes.

## Runtime safety gates

- Firmware does not call WiFi.begin or open the Cloud WebSocket until Wi-Fi credentials, device bearer credential, endpoint, and CA trust material have an approved secure provisioning and storage path.
- Do not hardcode credentials, commit secrets, print secrets to Serial, or store long-lived secrets in ordinary unencrypted NVS.
- The current firmware composes the protocol dispatcher and inbound frame routing when a provisioned device identity exists, but that does not mean the network session is active.
- The display and touch adapters remain disabled pending verification of the exact CYD revision, display controller, SPI wiring, XPT2046 pins, and calibration.
- LittleFS archive recovery is fail-closed; automatic formatting is disabled.
- No firmware flash, Cloud deployment, eFuse/security-fuse operation, flash erase, or storage repartition is implied by CI success. These operations require explicit owner approval and a board-specific recovery procedure.

## Hardware baseline

The current ordered hardware baseline is the **V3 ESP32-2432S024R CYD-based design**, physically oriented in landscape. Do not silently substitute the older ESP32 DevKit V1 concept.

Known observations on the current board include ESP32-D0WD-V3, 4 MB flash, no PSRAM, an XPT2046 resistive-touch controller, onboard RGB channels observed active-low on GPIO4/16/17, and an LDR reading on GPIO34. These observations do not establish the display controller or a complete verified pin map.

The uploaded SMART_HEART_Project_Spec.md.txt is Revision 1.0 and describes an earlier preliminary ESP32 DevKit V1 / ST7789 / potentiometer concept. Keep it as historical reference; do not use its pin map as the current V3 wiring specification.

## Product roadmap

Approved product capabilities include:

- Interactive Inbox and Memory Timeline.
- Custom Lighting Studio, Ambient Mode, and Quiet Hours.
- Time Capsules and Message Reactions.
- Privacy PIN / Secret Messages (a PIN gate is not encryption).
- Device Health Center.
- Two-way communication using predefined device quick actions and owner-authored messages.
- Remote device configuration and secure firmware OTA.
- SD-backed local message and memory archive.

Roadmap approval does not mean a feature is implemented. Use the subsystem table above for implementation status.

## Engineering constraints

- Keep media transfer separate from real-time control events; do not send image/video payloads through the real-time messaging channel.
- Design for bounded RAM on the ESP32; do not assume external PSRAM or a full-screen framebuffer.
- Support offline behavior, durable local queues, idempotent processing, and reconnect-safe synchronization.
- Never commit passwords, private keys, service-role keys, or device secrets.
- Keep unresolved board-specific assumptions explicit and testable.
- Keep development and deployment within the zero-cost constraint wherever feasible; do not introduce paid services or upgrades without approval.
- Completion requires requirements, implementation, tests and results, documentation, a commit, and integration with dependent modules.