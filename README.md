# SMART HEART — A Connected Memory

A two-way connected desk companion combining a landscape touchscreen, ambient heart lighting, remote messages, private photo memories, and a synchronized personal archive.

## Current engineering status — 2 January 2027

**Release decision: NOT PRODUCTION-READY.** The main branch contains the lighting telemetry/private ImageKit media integration, protected credential-store adapter, fail-closed Wi-Fi/SNTP/WebSocket startup, touch-driven microSD photo gallery, and bounded owner-approved device-claim API. PRs #124–#128 are merged. The active Worker remains version 12 from 1 January 2027; the post-merge main source has not been deployed. Secure phone pairing is not integrated and the physical device has not been provisioned.

See the [current engineering status and release gates](docs/implementation/CURRENT-STATUS-2027-01-02.md) and the [CYD ESP32-2432S024R hardware baseline](docs/hardware/CYD-ESP32-2432S024R-BASELINE.md).

**Latest live cloud checkpoint — 1 January 2027:** [Read the verified Cloudflare/GitHub state and remaining acceptance gates](docs/implementation/LIVE-CLOUD-CHECKPOINT-2027-01-01.md). This checkpoint records read-only account metadata and explicitly separates CI success from live end-to-end acceptance.

| Subsystem | Source status | Verified boundary / remaining work |
|---|---|---|
| Cloud Worker/API | Implemented source | Owner/device authorization, messages, reactions, Time Capsules, versioned configuration, DeviceRoom WebSockets, private ImageKit photo upload, durable media queue/status, and lighting telemetry exist in source. The active Worker is version 12 from 1 January 2027. The merged main source after PR #128 has not been deployed; exact source parity and live acceptance remain unverified. |
| Owner dashboard | Implemented source; Vercel static build deployed | Device management, owner message composer/history, reactions, Time Capsules, Memory Timeline search/filters, lighting/configuration, Device Health, private photo upload/gallery/preview. The Vercel static deployment returns HTTP 200 for the page but its API route currently returns 404; use the Cloudflare Worker same-origin app. |
| Firmware message/quick-action core | Implemented source; native tests pass | Bounded protocol parsing, message persistence/ACK, and durable quick-action outbox exist. End-to-end operation requires secure provisioning and a live device session. |
| Firmware networking | **PARTIAL — protected startup gate integrated** | Wi-Fi station startup runs only after the encrypted-NVS store reports `ProtectedReady` and a valid connection config is loaded. Arduino Wi-Fi persistence is disabled; SNTP starts; CA-pinned WebSocket startup waits for trusted UTC. The current default board build remains fail-closed because secure NVS prerequisites and authenticated provisioning are not yet present. |
| Firmware media/gallery | **SOURCE IMPLEMENTED; PHYSICAL ACCEPTANCE PENDING** | The conditional media handler performs bounded HTTPS transfer, SHA-256 verification, SD storage and display. The More → Photo Gallery screen lists up to 64 saved JPEGs and supports previous/next touch navigation; touching a full-screen photo returns to the gallery. Cloud delivery/ACK and on-board display/SD acceptance remain unverified. |
| Lighting synchronization | **SOURCE IMPLEMENTED; LIVE ACCEPTANCE PENDING** | Firmware reports RGB PWM command values to the Worker; the Worker validates/persists the report and the dashboard displays it separately from desired settings. These values are not optical feedback. |
| Production D1 | Migrations applied | Production D1 has migrations `0001`–`0006` only; source migrations `0007` and `0008` are not applied remotely. Last verified counts: one owner account, one owner credential, zero devices, and zero media records. |
| Media object storage | Private ImageKit integration in source | New uploads are sent server-side to ImageKit as private files; D1 stores the ImageKit file path and media integrity metadata. Owner/device reads use short-lived signed URLs. No R2 binding or bucket is required. |
| Display/touch/RGB/SD | Hardware baseline known; release acceptance pending | CYD board, ILI9341, XPT2046, active-low RGB, and SDHC slot were previously bench-observed. The gallery and new network path still need physical tests. |
| Privacy PIN/Secret Messages | Incomplete | A privacy preview preference is not a PIN verifier, encryption, or secure secret-message storage. |
| Secure OTA | Not implemented | Signed image/manifest verification, authorization, rollback, anti-rollback, and recovery remain required. |

## Latest GitHub and CI evidence — 2 January 2027

- [PR #81](https://github.com/Mina-Adel-dot/SMART-HEART/pull/81) merged: lighting telemetry, private ImageKit media path, encrypted-NVS adapter, and conditional device media handler.
- [PR #83](https://github.com/Mina-Adel-dot/SMART-HEART/pull/83) merged: protected Wi-Fi/SNTP/WebSocket startup gate. Firmware Core Validation, Firmware Native Core Tests, and ESP32 PlatformIO Build passed.
- [PR #84](https://github.com/Mina-Adel-dot/SMART-HEART/pull/84) merged: touch-driven microSD gallery. Firmware Core Validation, Firmware Native Core Tests, and ESP32 PlatformIO Build passed for the gallery source commit.
- [PR #120](https://github.com/Mina-Adel-dot/SMART-HEART/pull/120) merged: firmware size optimization without changing the partition layout.
- [PR #121](https://github.com/Mina-Adel-dot/SMART-HEART/pull/121) merged: subtle incoming-message lighting cue after durable persistence, with replay deduplication and quiet-hours/config handling.
- [PR #122](https://github.com/Mina-Adel-dot/SMART-HEART/pull/122) merged: media WebSocket replay/ACK coverage and owner-dashboard reconnect/reconciliation cleanup.
- PR #124–#126 merged: engineering status, secure-provisioning gap analysis, and first-time provisioning fail-closed gate.
- PR #127 merged: owner dashboard pairing entry point disabled until the phone portal and protected claim client are integrated.
- PR #128 merged: device-claim request bodies are bounded to 1 KiB and malformed/oversized bodies are rejected.
- Latest verified main commit: `7d23af36990357f6d9047cb5850bf40774ba529c`. PR #128 verification passed Cloud Worker typecheck, 6 test files / 60 tests, dashboard/mock syntax checks, and Wrangler deployment dry-run.
- Latest verified ESP32 image is 1,309,502 bytes against a 1,310,720-byte OTA slot (1,218 bytes headroom). Do not add firmware features until flash headroom is recovered.
- Earlier lighting telemetry source also passed Cloud Worker Validation. No firmware upload was performed by CI.

**CI success is compile/test evidence only.** It does not prove secure provisioning, cloud deployment of the latest Worker, or physical-device behavior.

## Deployment state

- Canonical same-origin app/API target: `https://smart-heart-api.smartheart.workers.dev`. The workers.dev subdomain is enabled; version 10 was deployed on 2026-12-26. Its binding metadata includes the ImageKit private key and the configured ImageKit endpoint, and bundle inspection found no R2 binding. Exact source parity and live HTTP/media/WebSocket acceptance are not yet established.
- Vercel production static page is deployed and returns HTTP 200. Its API route currently returns 404 because no API/WebSocket proxy is configured; it is not the connected production app.
- Cloudflare D1 migrations are present and owner login records exist. No device is registered yet.
- R2 is not used by the current architecture. Cloudflare metadata confirms `IMAGEKIT_PRIVATE_KEY` exists as a Worker secret binding and `IMAGEKIT_URL_ENDPOINT` is set to the expected ImageKit endpoint; successful live upload and signed delivery still need testing.

## Current board baseline

The current hardware baseline is the **ESP32-2432S024R HW-950 CYD**, ESP32-D0WD-V3 rev 3.1, 4 MB flash, no PSRAM, ILI9341 display controller, and XPT2046 resistive touch. The integrated microSD slot was previously tested using SPI CS=GPIO5, MOSI=GPIO23, MISO=GPIO19, SCK=GPIO18 and identified as SDHC. Onboard RGB channels were observed active-low on GPIO4/16/17; LDR input is GPIO34.

The uploaded Revision 1.0 project spec describes an earlier ESP32 DevKit V1 / ST7789 / potentiometer concept. It is historical reference and must not override the current CYD hardware baseline. The board-specific evidence and acceptance boundary is documented in [CYD-ESP32-2432S024R-BASELINE.md](docs/hardware/CYD-ESP32-2432S024R-BASELINE.md).

## Product capabilities and implementation boundaries

- Owner-authored messages and fixed device quick actions: source exists; end-to-end delivery requires secure provisioning and a live device session.
- Remote lighting settings and device-reported PWM telemetry: source exists; live two-way synchronization requires the current Worker deployment, provisioning, and physical acceptance.
- Photo memories: new uploads use private ImageKit files; older ImageKit files remain compatible. Device media transfer, checksum validation, SD storage/display, and local gallery browsing are implemented in source; cloud delivery and physical acceptance remain open.
- Local message archive: SD hardware was previously tested; sustained writes and power-loss recovery still require board validation.
- Privacy PIN/Secret Messages and secure OTA: incomplete. A PIN preview preference is not encryption.
- Private owner access and per-device credentials are intended; no public unauthenticated access to personal memories is intended.

## Security and release constraints

- Do not hardcode credentials, commit secrets, print secrets to Serial, or store long-lived device secrets in ordinary unencrypted NVS.
- The encrypted-NVS adapter reports readiness only when NVS encryption is configured, an NVS keys partition exists, and Flash Encryption release-mode checks pass. It does not enable encryption or burn eFuses.
- Do not enable Flash Encryption, Secure Boot, eFuses, repartition flash, erase storage, or format the SD card as an unattended step. These operations require an explicit owner-approved, board-specific recovery plan.
- Keep all ImageKit media private and use short-lived signed reads.
- Do not treat source implementation, compile, or CI as proof of physical-device operation or current production deployment.
- Do not flash final firmware until secure provisioning, Cloud setup, build validation, and physical peripheral tests are complete.

## Remaining release gates

1. Verify `IMAGEKIT_PRIVATE_KEY` is configured as a Cloudflare Worker secret and `IMAGEKIT_URL_ENDPOINT` matches the existing ImageKit account.
2. Deploy merged Worker/web assets to `smart-heart-api`; verify health, login, owner/device APIs, WebSocket, message, ImageKit private upload/signed preview/device download, and lighting routes against the exact deployed source.
3. Fix or retire the Vercel static mirror's API 404; keep the Cloudflare Worker origin as canonical until a same-origin proxy and WebSocket path are validated.
4. Register the first device from the owner dashboard and implement/review an authenticated provisioning/reset/recovery transport that writes only through the protected store.
5. Prepare a separate secure PlatformIO environment and board-specific partition/recovery plan. Review root-of-trust and flash-security choices before any irreversible fuse operation.
6. After physical security prerequisites are verified, provision Wi-Fi credentials, device ID/token, and root CA; then verify Wi-Fi reconnect, trusted time, TLS/WSS reconnect, durable command replay, and ACKs.
7. Complete physical acceptance for display, touch, gallery browsing, photo transfer/checksum, SD archive recovery, RGB, power, and SPI coexistence.
8. Complete end-to-end owner↔device tests for messages, quick actions, configuration, lighting telemetry, photos, and gallery.
9. Implement Privacy PIN/Secret Messages and signed secure OTA with rollback/recovery.
10. Run full CI, browser/Worker integration tests, security review, and physical acceptance before production release.

The project is complete only when implementation, tests, evidence, deployment, and physical acceptance all pass—not when the source files merely exist.
