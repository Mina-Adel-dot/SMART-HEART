# SMART HEART — Current Engineering Status

**Checkpoint:** 2026-12-22  
**Repository:** `Mina-Adel-dot/SMART-HEART`  
**Current main:** `4d21200f1f71c10ca3ed36f707c76b8abf29ebb2` at branch creation  
**Release decision:** Not production-ready; no firmware upload or Cloud deployment has been performed.

This file is the current status snapshot. Older phase documents and READMEs contain historical checklists and may lag behind merged work; use this checkpoint together with the release gates.

## Recently merged

- **PR #30 — Device Health Center:** owner-authorized health endpoint reports live WebSocket session counts and last authenticated device activity; dashboard displays observation time and connection state.
- **PR #31 — Memory Timeline search and filters:** local search and sender/delivery filters, with counts and empty states. Filters do not mutate message delivery state.
- **PR #48 — CYD runtime integration:** firmware application now initializes the ILI9341/XPT2046 adapter, four-point calibration flow, CRC-protected NVS calibration persistence, calibrated touch navigation and the onboard active-low RGB indicator. Remote lighting settings and Ambient/Quiet Hours are applied in the runtime.
- **PR #49 — CYD display build fix:** corrected concrete display member access and removed per-text heap allocation from the display renderer. The ESP32 PlatformIO workflow completed successfully, including firmware checksum/build metadata generation and build-candidate artifact upload. This is a compile artifact, not a board flash.

## Completed after the initial checkpoint

- **PR #50 — Calibration touch debounce:** merged. A reusable 40 ms stable-edge debouncer now gates calibration taps; native tests cover bounce, held contact, release and millis rollover. The adapter lifecycle documentation was corrected.
- **PR #52 — Timeline initial state:** merged. Initializes search/filter state before the first message render, preventing the initial dashboard timeline from throwing on an undefined query.
- **PR #53 — CYD hardware documentation:** merged. Runtime, board verification and local checklist docs now reflect integrated display/touch/onboard-RGB initialization while preserving the final physical-upload gate.
- **Mainline target build:** ESP32 PlatformIO workflow for the current main commit is still running; do not treat it as verified until the compile and artifact steps complete.

## Implemented in source / CI scope

- Cloud owner/device authorization, device credential rotation/revocation, role-separated WebSockets, message endpoints, Time Capsules, reactions, versioned remote configuration, Device Health and dashboard assets.
- Dashboard owner session, device management, message composer/history, Memory Timeline search/filters, reactions, Time Capsules, lighting/ambient/quiet-hours settings, privacy-preview preference, and Device Health.
- Firmware protocol/core: message codecs and bounded archive, idempotent inbound message persistence, strict ACK dispatch, durable quick-action outbox, versioned configuration validation/persistence, LittleFS two-slot archive, landscape UI model/renderer, touch calibration wizard and codec, touch navigation, CYD display/touch adapters, onboard RGB output.
- Automated native tests and generic ESP32 target compilation.

## Still blocked or incomplete

1. **Secure device provisioning:** no approved protected-at-rest source for Wi-Fi credentials, device bearer token, endpoint and CA trust anchor. Ordinary Preferences NVS is not acceptable for long-lived secrets. Therefore Wi-Fi and WSS startup remain disabled and fail-closed.
2. **Full connected runtime:** provisioning, reconnect/backoff, heartbeat, sync cursor, replay and end-to-end owner↔device message lifecycle need integrated testing after the security gate.
3. **SD archive integration:** the physical SD slot was previously verified for mount and basic read/write, but the production archive adapter is not selected in runtime. Sustained operation, corruption recovery, power-loss recovery and SD/display SPI coexistence remain unverified.
4. **Secure OTA:** signed manifest/image verification, compatibility checks, safe staging, post-boot confirmation and rollback are not implemented.
5. **Remaining product UI:** device-side reactions, Time Capsule flows, Privacy PIN/Secret Messages and the full dashboard privacy/OTA workflows remain incomplete. The privacy-preview preference is not encryption.
6. **Physical hardware validation:** display controller/pin map, touch pressure/coordinate calibration, NVS calibration persistence, onboard RGB PWM, SD/display coexistence, power behavior and final device flows need the actual board.
7. **Cloud deployment:** production D1 ID/migrations, Cloudflare Access AUD/domain, secrets, owner bootstrap and live authorization checks require the owner's account configuration.

## Board upload order — unchanged

- Do not erase flash, format SD, repartition storage, enable eFuses, or deploy production Cloud resources as part of unattended work.
- Complete software/security/Cloud/OTA/storage gates first.
- Perform non-display hardware diagnostics only when the board is available and after the exact wiring is confirmed.
- **The integrated display-enabled firmware upload remains the final planned board upload**, after the release candidate is built, checksummed and all earlier gates pass.
- A successful CI compile never proves physical peripheral operation or production readiness.

## Next engineering order

1. Finish PR #50 and verify native tests + PlatformIO compile.
2. Continue secure provisioning architecture and tests without enabling networking or committing secrets.
3. Complete message lifecycle/reconnect/sync and dashboard-to-Worker integration tests.
4. Implement and test secure OTA.
5. Complete remaining privacy/device product flows.
6. Integrate SD archive in the final storage phase and test recovery.
7. Run exact release candidate CI and security review.
8. Only then perform the final display-enabled board upload and physical acceptance.
