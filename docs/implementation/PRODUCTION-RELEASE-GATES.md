# SMART HEART — Production Release Gates

**Status:** Active release checklist  
**Target:** Final production-capable product, not a demo  
**Branch:** `codex/connected-memory-implementation`

This document separates implemented code from external account configuration, physical hardware verification, and release evidence. A checked code item does not imply that the deployed service or physical device has passed production verification.

## 1. Owner identity and device authorization

| Gate | Current state | Evidence / next action |
|---|---|---|
| Cloudflare Access JWT signature verification in Worker | Implemented; latest branch CI passed | Validate RS256 signature against Access JWKS, issuer, audience, temporal claims, and signed email |
| Single-owner D1 identity | Schema and Worker flow implemented | Create the production D1 database and apply migration |
| One-time owner bootstrap | Implemented | Configure Access allowlist and bootstrap secret; bootstrap once; rotate/remove secret immediately afterward |
| Per-device credential | Implemented | Provision device; securely store the one-time credential outside source control |
| Credential rotation and revocation | Implemented | Verify against the production D1 record and test old credential rejection |
| Owner/device WebSocket separation | Implemented | Access protects owner route; device route bypasses interactive Access and requires its own bearer credential |
| Cross-origin write rejection | Implemented | Verify production browser origin and Access path configuration |
| Access allowlist | Not configured in repository | Configure one exact owner email in Cloudflare Access; no wildcard domain or public signup |
| Production secrets | Not configured in repository | Set team domain, exact Access AUD, and bootstrap secret as Worker secrets/vars |

## 2. Cloud service deployment

- [ ] Create production D1 database and record its database ID.
- [ ] Replace the placeholder D1 ID in `cloud/worker/wrangler.toml` with the actual production ID.
- [ ] Apply D1 migrations remotely and verify the migration list.
- [ ] Create/verify the Cloudflare Access self-hosted application.
- [ ] Protect `/api/v1/*` and `/ws/owner/*` with Email OTP and a single-owner Allow policy.
- [ ] Exclude `/api/devices/*` and `/ws/device/*` from interactive Access login; Worker-level device authentication remains mandatory.
- [ ] Configure Worker secrets without committing values.
- [ ] Deploy Worker to a controlled environment.
- [ ] Verify health, owner login, bootstrap, device provisioning, message delivery, quick actions, ACKs, replay, rotation, and revocation.
- [ ] Remove/rotate the bootstrap secret after successful bootstrap.
- [ ] Confirm logs and error responses do not expose credentials, message content, or JWTs.

## 3. Product and firmware integration

Approved product scope includes Interactive Inbox, Memory Timeline, Custom Lighting Studio, Time Capsule, Message Reactions, Privacy PIN / Secret Messages, Device Health Center, Ambient Mode + Quiet Hours, two-way communication, remote configuration, and secure firmware OTA.

Implementation constraints:
- No environmental or biometric sensors.
- Physical device UI is landscape-first; follow `docs/ui/DEVICE-LANDSCAPE-UI.md`.
- Device UI is touchscreen-only; no on-device free-text keyboard.
- Device-to-owner messages use predefined quick actions; owner free text is composed in the dashboard.
- Device health uses software/network/storage telemetry only.
- SD card is the intended final long-term archive and is deferred until the final phase; the current firmware uses a two-slot CRC-checked LittleFS archive as pre-SD persistent storage. NVS holds settings and recovery metadata.
- Remote content/configuration updates remain separate from firmware OTA.
- Firmware OTA requires authenticated metadata, cryptographic signature and integrity checks, compatibility checks, safe staging, power checks, post-boot health confirmation, and rollback/recovery.

Current gates:
- [ ] Integrate the persistent quick-action queue into the firmware application/network manager.
- [x] Add a two-slot LittleFS pre-SD archive adapter with generation counters, CRC32, staged read-back verification, and fallback to the newest valid slot; physical power-loss validation remains pending.\n- [ ] Implement the final SD archive adapter and recovery behavior.
- [ ] Implement device-side credential provisioning and secure storage.
- [ ] Implement reconnect, retry, ACK and deduplication against the Cloud protocol.
- [ ] Complete the owner dashboard, including approved product features and responsive mobile layout.
- [x] Cloud versioned configuration API: strict schema v1, owner-scoped writes, device-authenticated reads, optimistic concurrency, D1 persistence, offline catch-up, and live WebSocket push (Cloud CI verification pending at this commit).
- [x] Implement device-side strict configuration parsing, monotonic version handling, NVS persistence, and applied/rejected acknowledgement generation in the firmware core; target build and device integration tests pending.\n- [x] Add dashboard configuration controls and apply-status display; final browser/device end-to-end test remains pending.
- [ ] Implement remaining approved product features against the shared protocol and data model.
- [ ] Complete signed OTA and rollback tests.
- [x] Add a platform-independent UI view model and calibrated touch-coordinate mapper with native tests for landscape rotation transforms; physical calibration and XPT2046 driver integration remain pending.
- [x] Add native-tested touch debouncing and edge-triggered navigation; physical XPT2046 sampling, pressure detection, calibration and hardware integration remain pending.
- [x] Add and native-test the hardware-neutral `DeviceUiSession` composition path from mapped touch samples through navigation, view-model generation, and renderer calls; concrete TFT/XPT2046 adapters and runtime wiring remain pending.
- [ ] Test landscape display rotation and touch-coordinate calibration on the physical ESP32-2432S024R in the final physical display/touch release phase only.
- [ ] Test LittleFS mount, dual-slot recovery, and interrupted writes on the physical board; no production flash until the firmware release candidate is reviewed.
- [ ] Verify SD card behavior on actual hardware after installation.
- [ ] Run end-to-end tests with the physical device and production-like Cloud environment.\n- [ ] Do not upload display-enabled firmware before all software, cloud, security, OTA, storage, and non-display hardware gates pass; the final integrated display firmware upload is the last planned board upload.

## 4. Release evidence required

A final release may be called production-ready only when all applicable evidence is recorded:

1. CI is green on the exact release commit.
2. Cloudflare D1 migrations are applied and verified in the target environment.
3. Access policy, Worker secrets, and owner binding are verified without publishing secret values.
4. Live API and WebSocket authorization tests pass for both allowed and denied cases.
5. Owner-to-device and device-to-owner messages are persisted, deduplicated, acknowledged, and recovered after reconnect.
6. SD archive and firmware recovery tests pass on physical hardware.
7. OTA authenticity, compatibility, power safety, health confirmation, and rollback tests pass.
8. Dashboard and landscape device UI flows pass accessibility, responsiveness, and end-to-end acceptance checks.
9. No unresolved critical/high security findings remain.
10. Release notes, firmware version, Cloud protocol version, migration version, and rollback procedure are documented.

## 5. Current release decision

**Not production-ready yet.** The owner/device authorization code is implemented on the feature branch. The latest GitHub Actions run for commit `6e38ad8930ad632a477bbb9da60e0f986998f8b5` passed all three jobs: Cloud Worker validation, mock-device syntax, and owner-dashboard syntax. This verifies the code checks in that workflow, not production deployment or physical hardware behavior.

Production D1, Access configuration, secrets, owner bootstrap, physical SD integration, firmware application integration, remaining dashboard/product features, and end-to-end hardware verification remain release gates.

Never mark an item complete solely because its source code exists.
