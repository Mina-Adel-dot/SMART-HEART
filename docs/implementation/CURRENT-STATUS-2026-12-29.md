# SMART HEART — Current Engineering Status

**Checkpoint:** 2026-12-29 — ImageKit-only media migration branch  
**Repository:** `Mina-Adel-dot/SMART-HEART`  
**Release decision:** NOT PRODUCTION-READY. This checkpoint separates source implementation, CI validation, cloud deployment, and physical-device acceptance.

## GitHub delivery

- **PR #81 — Lighting telemetry, private ImageKit media, protected NVS adapter, and conditional device media handler:** merged.
- **PR #83 — Protected Wi-Fi/SNTP/WebSocket startup:** merged. The network runtime only starts from a valid configuration loaded by the protected store; Arduino Wi-Fi persistence is disabled; WebSocket startup waits for trusted UTC.
- **PR #84 — Touch-driven microSD photo gallery:** merged. The More screen opens a local gallery; the user can browse saved JPEGs and return from the full-screen image with touch.
- The Wi-Fi startup commit `c029083a2569393add12efdb10a4f4a3a1380934` passed Firmware Core Validation, Firmware Native Core Tests, and ESP32 PlatformIO Build.
- The gallery branch commit `f8c918500397e26db2f670a53807a88281e1b4bf` passed Firmware Core Validation and Firmware Native Core Tests. ESP32 PlatformIO Build is still running at this checkpoint. Do not treat the gallery as flash-ready until it passes.
- Earlier lighting telemetry source commit `2ff2a029fdbe5eb6e7a1aeab2902898e67db0f3e` passed all four workflows, including Cloud Worker Validation.

## Subsystem status

| Subsystem | Current status | Boundary |
|---|---|---|
| Cloud Worker/API | Implemented source; previously CI-tested | Owner authentication, devices, messages, reactions, Time Capsules, versioned configuration, DeviceRoom WebSockets, media queue/status, and lighting telemetry exist in source. The currently deployed Worker is older than merged main and still needs release deployment and live acceptance. |
| Owner dashboard | Latest frontend deployed to Vercel | Login, device management, owner messages, timeline/search, reactions, capsules, lighting settings, device health, private photo upload, and photo gallery UI are present. The Vercel static deployment returns HTTP 200 for the page but `/api/v1/auth/me` returns 404 because no API proxy is configured; it is not the canonical fully connected app endpoint. |
| Canonical app origin | Existing Cloudflare Worker deployment | `smart-heart-api.smartheart.workers.dev` has workers.dev enabled and serves the app/API on one origin. The deployed Worker is version 10 from 2026-12-26, not the latest merged source. |
| Owner authentication | Implemented source and production D1 records exist | Worker-owned username/password login uses PBKDF2-SHA-256 (310,000 iterations by default), random 12-hour session tokens, SHA-256 token hashes in D1, and Secure/HttpOnly/SameSite=Strict cookies. Owner and owner-credential records exist in production D1. |
| Production D1 | Migrations applied | Direct SQL confirms migrations `0001` through `0006` and the expected tables. One owner account and one owner credential exist; there are currently zero active devices and zero media records. |
| Media object storage | Private ImageKit integration implemented; live upload acceptance pending | New uploads use ImageKit's server-side upload API with `isPrivateFile=true`; D1 stores the validated ImageKit file path and SHA-256 metadata. Owner previews and device downloads fetch the private asset through a five-minute signed URL after Worker authorization. The R2 binding has been removed from `wrangler.toml` and the Worker environment; no R2 activation or bucket is required. Live ImageKit credentials and upload acceptance still need verification. |
| Firmware message/quick-action core | Implemented source; native tests pass | Bounded protocol parsing, message persistence/ACK, and durable quick-action outbox exist. End-to-end use still depends on secure provisioning and live network connectivity. |
| Firmware configuration/lighting | Partial | Versioned configuration parsing/application and RGB output exist. Device-reported PWM telemetry is implemented in source and shown separately from desired settings. PWM values are command levels, not optical feedback. |
| Firmware media | Source integration present; physical acceptance pending | The conditional media handler validates HTTPS/SHA-256 transfers and writes to the archive without formatting the SD card. Gallery code enumerates up to 64 local JPEGs and supports touch-driven previous/next navigation. PlatformIO build and board-level SD/display testing remain gates. |
| SD/archive | Partial | Runtime archive storage prefers SD and falls back to LittleFS without formatting. Earlier bench observations identified the integrated SD as SDHC. Power-loss recovery, sustained writes, and SD/display SPI coexistence still require physical testing. |
| Display/touch/RGB | Source and earlier bench observations; release acceptance pending | Board baseline: ESP32-2432S024R HW-950, ESP32-D0WD-V3 rev 3.1, 4 MB flash, no PSRAM, ILI9341, XPT2046, active-low RGB GPIO4/16/17, LDR GPIO34. Gallery and current screen changes still need visual/touch acceptance on the exact board. |
| Secure device provisioning/network | PARTIAL / BLOCKED ON HARDWARE | Protected Wi-Fi startup is now implemented but remains dormant unless the encrypted-NVS adapter reports `ProtectedReady` and a valid configuration is loaded. The default build/partition does not include an NVS keys partition or active NVS/Flash Encryption release configuration. There is still no authenticated provisioning/reset/recovery transport. |
| Privacy PIN/Secret Messages | Incomplete | A privacy preview flag is not a PIN verifier, message encryption, or secure secret storage. |
| Secure OTA | Not implemented | Signed image/manifest verification, authorization, rollback, anti-rollback policy, and recovery remain required. |

## Security and release constraints

- Never commit credentials, private keys, device bearer tokens, or service-role keys.
- Never store long-lived device secrets in ordinary unencrypted Preferences/NVS.
- The encrypted-NVS adapter refuses readiness unless NVS encryption is compiled/configured, the NVS keys partition exists, and Flash Encryption release-mode verification succeeds. It does not enable encryption or burn eFuses.
- Do not enable Flash Encryption, Secure Boot, eFuses, repartition flash, erase storage, or format the SD card as unattended work. These are high-impact/irreversible operations and require a board-specific recovery plan and physical verification.
- Keep ImageKit uploads private (`isPrivateFile=true`); keep the private API key only in Worker secrets and use short-lived signed reads.
- CI success is not evidence of hardware operation, secure provisioning, or live production deployment.
- No firmware was flashed as part of this checkpoint.

## Remaining release gates

1. Configure `IMAGEKIT_PRIVATE_KEY` as a Cloudflare Worker secret and verify `IMAGEKIT_URL_ENDPOINT`; test a private upload, signed owner preview, and device-authorized download.
2. Deploy the merged Worker and static assets to `smart-heart-api`; then test health, login, owner/device APIs, WebSocket, messages, private ImageKit media upload/preview/download, and lighting routes against that exact deployment.
3. Fix or explicitly retire the Vercel static mirror's API 404. The canonical connected app should remain on the Cloudflare Worker origin unless a same-origin proxy and WebSocket path are validated.
4. Register the first device from the owner dashboard. Implement and review an authenticated provisioning/reset/recovery transport that writes only through the protected store.
5. Prepare a separate secure PlatformIO environment and board-specific partition/recovery plan. Review root-of-trust and flash-security choices before any irreversible fuse operation.
6. After physical security prerequisites are verified, provision the Wi-Fi credentials, device ID/token, and root CA; then verify Wi-Fi reconnect, trusted time, TLS/WSS reconnect, durable command replay, and ACKs.
7. Complete physical acceptance for display, touch, gallery browsing, photo transfer/checksum, SD archive recovery, RGB, power, and SPI coexistence.
8. Complete end-to-end owner↔device tests for messages, quick actions, configuration, lighting telemetry, photos, and gallery.
9. Implement Privacy PIN/Secret Messages and signed secure OTA with rollback/recovery.
10. Run full current CI, browser/Worker integration tests, security review, and physical acceptance before production release.

## What is not claimed

This checkpoint does not claim the full product is finished, the latest Worker source is deployed, the device is connected to the cloud, photos/messages have been physically delivered, or the firmware is ready to flash.