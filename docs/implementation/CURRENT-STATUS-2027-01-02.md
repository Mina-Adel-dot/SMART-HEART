# SMART HEART — Current Engineering Status

**Checkpoint:** 2027-01-02  
**Repository:** `Mina-Adel-dot/SMART-HEART`  
**Main commit verified:** `7d23af36990357f6d9047cb5850bf40774ba529c`  
**Release decision:** NOT PRODUCTION-READY. This checkpoint separates merged source, automated validation, production deployment, and physical acceptance.

## GitHub delivery and validation

- **PR #120** — firmware OTA-size optimization; merged. No partition change.
- **PR #121** — subtle incoming-message lighting cue; merged. It triggers after durable persistence, suppresses duplicate/replay cues, and respects lighting policy. Physical RGB/quiet-hours acceptance remains open.
- **PR #122** — media WebSocket replay/ACK coverage and owner-dashboard reconnect synchronization; merged.
- **PRs #124–#126** — current engineering status, secure-provisioning gap analysis, and fail-closed first-time provisioning gate; all merged. PR #126 ensures only `NotProvisioned` may enter first-time setup. Integrity, unsupported schema, I/O failure, and invalid protected records remain recovery-required.
- **PR #127** — dashboard device-pairing entry point disabled until the local phone portal and protected claim client are integrated; merged.
- **PR #128** — device-claim request JSON is read through a bounded 1 KiB stream reader, with oversized-stream cancellation, malformed length/UTF-8 rejection, and regression coverage; merged.
- PR #128 final validation: Cloud Worker typecheck, 6 test files / 60 tests, dashboard/mock syntax checks, and Wrangler deployment dry-run passed. Production deployment was skipped.
- The latest main push workflow lookup returned Cloud Worker Validation success. Firmware CI evidence for the latest firmware merge is recorded in the PR #126 checkpoint comment: Firmware Core Validation, Firmware Native Core Tests, and ESP32 PlatformIO Build passed.
- No open pull requests were found at this checkpoint; release-tracking Issue #82 remains open.

## Firmware size and runtime constraints

- OTA application slot: **1,310,720 bytes**.
- Latest verified ESP32 image: **1,309,502 bytes**.
- Remaining headroom: **1,218 bytes** (approximately 0.09% of the slot).
- Reported RAM use: **59,272 / 327,680 bytes (18.1%)**.
- Do not add firmware features or change compiler/linker flags without a measured CI build against the exact main commit. Do not change partitions to hide the size constraint.
- Secure startup remains fail-closed. Wi-Fi and authenticated WebSocket startup require a valid protected credential record and trusted UTC; do not bypass storage, TLS CA/hostname, or time checks.

## Current physical board baseline

The target is ESP32-2432S024R HW-950 (ESP32-D0WD-V3 rev 3.1), 4 MB flash, no PSRAM, ILI9341 TFT, XPT2046 resistive touch, onboard active-low RGB on GPIO4/16/17, LDR on GPIO34, and integrated SDHC slot observed on SPI CS=GPIO5, MOSI=GPIO23, MISO=GPIO19, SCK=GPIO18. The 16 GB Hikvision C1 card was previously detected as SDHC. Physical acceptance of the complete runtime, shared SPI behavior, gallery, and lighting cue remains open.

The uploaded Revision 1.0 Master Engineering Specification describes an earlier ESP32 DevKit V1 / ST7789 / rotary-potentiometer / 12-RGB-LED concept. It is historical reference only, not valid wiring, PCB, BOM, power, or enclosure authority for the current CYD build. See `docs/hardware/CYD-ESP32-2432S024R-BASELINE.md` for the board-specific evidence boundary.

## Secure provisioning status

- The phone SoftAP remains a temporary placeholder. It serves a static information page and `/api/status` returns `setupAvailable:false`; it does not accept Wi-Fi credentials.
- The hardware-independent claim state machine, bounded provisioning frame codec, protected-store coordinator, and encrypted-NVS adapter are building blocks only. No concrete phone HTTP adapter or authenticated HTTPS `IAuthenticatedDeviceClaimClient` is connected.
- The owner-approved claim API and dashboard approval workflow exist in source, but dashboard pairing is intentionally hidden until firmware integration is real.
- The current PlatformIO configuration contains only generic `esp32dev`; it does not enable NVS encryption or provide the required `nvs_keys` partition. The encrypted-NVS adapter therefore refuses `ProtectedReady` on the current default build.
- CRC32 and readback detect corruption; they are not cryptographic authentication.
- Do not perform Flash Encryption, Secure Boot, eFuse, partition, or credential-storage activation until the exact board root-of-trust design and recoverability plan are reviewed and explicitly approved.

## Cloud and deployment boundary

- Canonical app/API target: `https://smart-heart-api.smartheart.workers.dev`.
- The latest read-only Cloudflare checkpoint reports production Worker `smart-heart-api` remains at Version 12, created 2027-01-01. No post-merge production deployment has been performed.
- Production D1 `smart-heart-db` has migrations `0001`–`0006` only. Source migrations `0007_device_setup_claims.sql` and `0008_owner_approved_device_claims.sql` are not applied remotely.
- Last verified production counts: one owner account, one owner credential, zero registered devices, and zero media records.
- The Worker uses private ImageKit media storage; no R2 binding is part of the current architecture.
- Vercel's static page is not the connected API deployment; its `/api/v1/auth/me` route previously returned 404. Keep Cloudflare same-origin as canonical until a proxy and WebSocket path are validated.
- Do not claim live media upload, signed preview, device download, or current-source deployment until those exact live acceptance checks pass.

## Remaining release gates

1. Recover meaningful firmware flash headroom with measured, behavior-preserving optimization; keep the OTA partition unchanged.
2. Implement the bounded, challenge-bound phone portal and concrete authenticated HTTPS claim client, with tests for replay, expiry, rate limits, owner rejection, malformed responses, TLS failures, and secret clearing.
3. Prepare a separate secure PlatformIO profile and partition/recovery design, but do not flash or activate irreversible security features until explicitly approved.
4. Review the cloud claim contract against the concrete device flow; apply D1 migrations and deploy Worker source only after separate explicit release approval.
5. Complete first-device owner approval and secure physical provisioning without long-lived credentials in ordinary NVS.
6. Complete physical display, touch, RGB, LDR, SD/gallery, SPI coexistence, photo integrity, power, and interrupted-write recovery acceptance.
7. Complete end-to-end owner↔device messages, quick actions, configuration, lighting telemetry, media replay/ACK, and gallery acceptance.
8. Implement Privacy PIN/Secret Messages with a documented threat model; a preview preference is not encryption.
9. Implement signed OTA authorization, manifest/image verification, rollback, anti-rollback, and recovery.
10. Resolve or retire the Vercel static mirror API 404.
11. Only after all gates pass, obtain explicit owner approval for final firmware flash and production release.

## Safety and release constraints

- This documentation checkpoint performs no firmware flash, partition change, SD format, eFuse/Secure Boot/Flash Encryption operation, D1 migration, production secret change, or production deployment.
- CI is source/build/test evidence only; it is not physical acceptance.
- Preserve existing photos. Never format or overwrite the SD archive as a troubleshooting shortcut.
- Keep private media private and use short-lived signed reads.
- Never weaken fail-closed behavior to make setup appear functional.

## Completion standard

The product is complete only when source, automated tests, exact deployed-source parity, secure provisioning, live cloud acceptance, and physical-device acceptance are all evidenced. A merged PR or passing CI alone is not release completion.
