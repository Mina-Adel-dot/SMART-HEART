# SMART HEART — Current Engineering Status

**Checkpoint:** 2027-01-02  
**Repository:** `Mina-Adel-dot/SMART-HEART`  
**Main commit verified:** `651ab2b64850d43657ab701bdc6aa5260cb23dc1`  
**Release decision:** NOT PRODUCTION-READY. This checkpoint distinguishes merged source, CI evidence, cloud deployment, and physical acceptance.

## GitHub delivery since the previous checkpoint

- **PR #120** — OTA firmware size optimization; merged as `7f0f5d508aa6b1d1ed7c79af0ea3f9df62fe2c67`. The partition layout was not changed.
- **PR #121** — subtle incoming-message lighting cue; merged as `93a850524517fad7aa68ec19e67c0547fb5102c7`. The cue occurs only after durable persistence, is deduplicated against replay, and respects quiet-hours/configuration. Physical RGB acceptance remains pending.
- **PR #122** — media WebSocket replay/ACK tests and owner-dashboard synchronization cleanup; merged as `651ab2b64850d43657ab701bdc6aa5260cb23dc1`.
- PR #122 verification reported passing: Worker typecheck, 6 test files / 58 tests, Node syntax checks, and protocol schema validation (7 schemas).
- Post-merge CI for the lighting-cue source passed Cloud Worker Validation, Firmware Core Validation, Firmware Native Core Tests, and ESP32 PlatformIO Build. CI does not prove physical behavior.
- No open pull requests were found in the repository at this checkpoint.

## Firmware constraints

- OTA application slot: **1,310,720 bytes**.
- Latest verified firmware image: **1,309,134 bytes**, leaving **1,586 bytes** of headroom.
- Reported RAM use: **59,272 / 327,680 bytes (18.1%)**.
- No partition change or firmware flash is included in this checkpoint. Avoid adding firmware features until meaningful flash headroom is recovered.
- Existing fail-closed secure startup remains in force. Do not bypass protected storage, trusted-time, or certificate validation gates.

## Current board baseline

The target board remains ESP32-2432S024R HW-950 (ESP32-D0WD-V3 rev 3.1), 4 MB flash, no PSRAM, ILI9341 display, XPT2046 resistive touch, onboard active-low RGB on GPIO4/16/17, LDR on GPIO34, and integrated SDHC slot previously observed on SPI CS=GPIO5, MOSI=GPIO23, MISO=GPIO19, SCK=GPIO18.

The supplied Revision 1.0 Master Engineering Specification describes an earlier ESP32 DevKit V1 / ST7789 / rotary-potentiometer / 12-RGB-LED concept. It is historical reference, not a valid wiring, PCB, or BOM authority for the current CYD board. The specification, BOM, pinout, and mechanical drawings still need a deliberate board-specific revision.

## Cloud and deployment boundary

- Canonical app/API target: `https://smart-heart-api.smartheart.workers.dev`.
- The 2027-01-02 Cloudflare architecture checkpoint reports that the currently deployed Worker deployment was created on 2027-01-01, while the 2027-01-02 merged `main` source had not yet been deployed.
- The Worker has the expected Assets, D1, Durable Object, and workers.dev connections. The current source uses private ImageKit media storage; no R2 binding is required.
- Vercel static page returns HTTP 200, but `/api/v1/auth/me` returns 404. It is not the connected API deployment; keep Cloudflare same-origin as canonical until a proxy/WebSocket route is validated.
- Production D1 has migrations `0001`–`0006`, one owner account and one owner credential, and zero active devices / zero media records at the last verified read.
- Do not claim live media upload, signed preview, device download, or current-source deployment until those exact live acceptance checks pass.

## Remaining release gates

1. Complete a separate secure PlatformIO environment, NVS key partition, authenticated provisioning/reset/recovery flow, and an approved board-specific recovery plan.
2. Review and approve the storage/root-of-trust design for ESP32-D0WD-V3 rev 3.1 before any irreversible flash-security/eFuse operation.
3. Verify current Worker secret/variable configuration and deploy merged `main` only after explicit release approval; then test login, owner/device authorization, WebSocket, private ImageKit upload, signed preview, and device-authorized download.
4. Register the first device and complete secure physical provisioning without writing long-lived credentials to ordinary NVS.
5. Complete physical acceptance for display, touch, RGB notification cue, LDR, SD/gallery, photo checksum/storage, power behavior, SPI coexistence, and SD recovery after interrupted writes.
6. Complete end-to-end owner↔device message, quick-action, configuration, lighting telemetry, media replay/ACK, and gallery tests.
7. Implement Privacy PIN/Secret Messages with a threat model; a preview preference is not encryption.
8. Implement signed OTA authorization, manifest/image verification, rollback, anti-rollback, and recovery.
9. Resolve or retire the Vercel static mirror API 404.
10. Only after all gates pass, obtain explicit owner approval for final firmware flash and production release.

## Safety and release constraints

- No firmware flashing, partition changes, SD formatting, eFuse/Secure Boot/Flash Encryption operations, D1 migrations, production secret changes, or production deployment are performed by this documentation update.
- CI is compile/test evidence only, not physical acceptance.
- Existing photos must be preserved; do not format or overwrite the SD archive.
- Keep private media private and use short-lived signed reads.
- Do not weaken fail-closed security gates to make the demo appear connected.

## Completion standard

The product is complete only when source, automated tests, exact deployed-source parity, secure provisioning, live cloud acceptance, and physical-device acceptance are all evidenced. A merged PR or passing CI alone is not release completion.
