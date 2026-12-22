# SMART HEART — Release Candidate Checkpoint

**Checkpoint date:** 2026-12-22  
**Working branch:** `agy/final-release-20261222`  
**Base:** `main` at `60d333dfbf534c4c9c7dc10e9f035d00bc6b558a`  
**Release classification:** Engineering release candidate in progress — **not production-ready**

This document records verified repository evidence and external gates. It must be updated only when new evidence exists.

## Verified repository baseline

- PR #16 (D1-authoritative device configuration reconnect) was merged into `main`.
- The merge commit is `60d333dfbf534c4c9c7dc10e9f035d00bc6b558a`.
- The PR-head Cloud Worker validation, mock-device syntax, and owner-dashboard syntax jobs passed before merge.
- GitHub Actions reports the Cloud Worker Validation workflow for the merge commit completed successfully: run [50930707287](https://github.com/Mina-Adel-dot/SMART-HEART/actions/runs/50930707287).
- The PlatformIO project currently targets the generic `esp32dev` Arduino environment. CI compiles firmware but does not upload it.
- The owner dashboard and mock device are software components. Their automated checks do not prove a live Cloudflare deployment or physical device operation.

## Exact release-branch CI evidence

All checks below ran against head commit `3ac1aa1083e5f2a9ee7071283c3c7b2ad785ec27`:

| Workflow | Result | Run |
|---|---|---|
| Firmware Native Core Tests | PASS | [50943004071](https://github.com/Mina-Adel-dot/SMART-HEART/actions/runs/50943004071) |
| Firmware Core Validation | PASS | [50943004855](https://github.com/Mina-Adel-dot/SMART-HEART/actions/runs/50943004855) |
| Cloud Worker Validation | PASS | [50943004124](https://github.com/Mina-Adel-dot/SMART-HEART/actions/runs/50943004124) |
| Protocol Validation | PASS | [50943004112](https://github.com/Mina-Adel-dot/SMART-HEART/actions/runs/50943004112) |
| ESP32 PlatformIO Build (push event, same exact SHA) | PASS | [50942999001](https://github.com/Mina-Adel-dot/SMART-HEART/actions/runs/50942999001) |

The successful PlatformIO run compiled the `esp32dev` Arduino environment without uploading to hardware, generated `SHA256SUMS.txt` and `BUILD-METADATA.txt`, and uploaded artifact `smart-heart-firmware-esp32dev-3ac1aa1083e5f2a9ee7071283c3c7b2ad785ec27`. The artifact is 467,249 bytes and expires on 2026-12-29. This is a reproducible **build candidate**, not a board-validated firmware release.

A separate pull-request-triggered PlatformIO run was still pending when this checkpoint was refreshed; the successful push-triggered build above used the identical commit SHA.

## Current implementation boundary

### Firmware

The application initializes the durable quick-action queue, LittleFS archive, configuration manager, protocol dispatcher (only when a provisioned device ID is present), and lighting logic.

The current application deliberately keeps the network session fail-closed. Secure Wi-Fi provisioning, device credential provisioning/storage, trusted CA provisioning, and runtime invocation of the WebSocket transport are not complete as a production path. The current boot log explicitly reports this boundary.

The physical display/touch and RGB GPIO remain disabled pending verified board pinout and driver integration. Do not infer display wiring from the preliminary DevKit/ST7789 concept document.

The SD card was separately verified on the actual board using CS=GPIO5, MOSI=GPIO23, MISO=GPIO19, SCK=GPIO18. That test proves the card interface mounted in the tested configuration; it does not prove that SD archive storage is integrated into the application or that SD and display can operate together.

### Cloud and dashboard

The Worker includes owner/device authorization, D1-backed device configuration, WebSocket roles, message/ACK handling, and configuration synchronization. The dashboard includes owner session checks, device management, message history, reactions, Time Capsules, and remote configuration controls.

A green CI run is not evidence that production D1, Cloudflare Access, Worker secrets, owner bootstrap, domain routing, or a physical device have been configured and verified.

### OTA

Secure firmware OTA is not implemented. Partition-table entries alone are not an OTA implementation. Do not enable OTA or describe it as available until signature verification, compatibility checks, safe staging, post-boot health confirmation, and rollback/recovery have been implemented and tested.

## Release gates still requiring evidence

- [x] Run native firmware tests on this exact branch commit.
- [x] Run the PlatformIO Arduino build on this exact branch commit and retain the generated binary and build metadata.
- [x] Run Cloud Worker typecheck and tests on this exact branch commit.
- [x] Run protocol validation and dashboard/mock-device syntax checks on this exact branch commit.
- [ ] Verify that the firmware runtime has a complete, secure provisioning and network lifecycle before enabling network access.
- [ ] Integrate and test durable inbound-message and quick-action ACK behavior in the application runtime.
- [ ] Implement and test the SD archive adapter behind the storage interface; preserve existing LittleFS/NVS data and never auto-format.
- [ ] Verify display controller, display pins, touch sampling/calibration, and RGB electrical behavior on the actual CYD board.
- [ ] Verify coexistence of display and SD SPI on the actual board.
- [ ] Configure production Cloudflare D1, migrations, Access policies, and secrets without committing secret values.
- [ ] Complete owner-dashboard and mock-device end-to-end tests against a configured Worker/D1 environment.
- [ ] Complete physical power, storage-recovery, connectivity, and message-delivery tests.
- [ ] Implement and validate secure OTA before claiming OTA capability.

## Safety and release policy

- No firmware flashing, cloud deployment, destructive storage operation, eFuse change, or credential provisioning is performed by this repository-only checkpoint.
- Never log or commit owner/device credentials, bootstrap secrets, private keys, or tokens.
- Keep TLS verification enabled; no insecure fallback.
- Keep unverified hardware outputs disabled.
- Preserve the user's existing dirty local worktree at `D:\SMART-HEART\connected-memory`.
- Use zero-cost tooling and services; do not enable paid plans or billing without explicit approval.

## Release decision

**Current decision: NOT READY for production or an all-features physical release.**

A software build artifact may be called a *firmware build candidate* only after the exact commit's PlatformIO build succeeds. It must not be described as a working connected device until secure provisioning, runtime transport, physical UI/output integration, storage integration, and end-to-end hardware checks pass.

The immediate objective is to close software-only gaps, run exact-commit CI, and produce reproducible build artifacts plus a precise list of owner-side hardware and Cloud actions.


## Post-merge verification — 2026-12-22 (main)

The repository's current `main` head is `1abc52576ef9fb094b94d1c6742fa6cd3bad203c` (PR #25 merge).

| Workflow | Result | Run |
|---|---|---|
| CYD Display Touch Probe Build | PASS | [50948372126](https://github.com/Mina-Adel-dot/SMART-HEART/actions/runs/50948372126) |
| ESP32 PlatformIO Build | PASS | [50948371712](https://github.com/Mina-Adel-dot/SMART-HEART/actions/runs/50948371712) |

Artifacts produced on the exact main commit:

- Diagnostic probe: `smart-heart-cyd-display-probe-1abc52576ef9fb094b94d1c6742fa6cd3bad203c`, 210,478 bytes, SHA-256 `d633c926156f8fe64b59bdd8f54d0919080ab777c3e04a9151ec3d202da718f6`.
- Main firmware build candidate: `smart-heart-firmware-esp32dev-1abc52576ef9fb094b94d1c6742fa6cd3bad203c`, 467,277 bytes, SHA-256 `ad3b390a446c4be33806b2a7d732850c97470bd522455f83d2048b465cd132c8`.

Both artifacts expire on 2026-12-29. These are CI build artifacts only. Neither has been uploaded to the physical board; the probe is diagnostic-only, and the main firmware still keeps display/touch/RGB and network activation gated.

The current implementation sequence now reserves physical display-enabled firmware upload and touch calibration for the final board phase, after software, Cloud, security, OTA, storage, and non-display hardware gates. The display adapters may be implemented and compiled earlier, but no display firmware is to be flashed during those phases.
