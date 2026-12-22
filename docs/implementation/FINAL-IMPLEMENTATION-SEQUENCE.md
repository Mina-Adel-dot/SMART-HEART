# SMART HEART — Final Implementation Sequence

**Target:** Final connected product release, not a prototype.
**Working branch:** `codex/connected-memory-implementation`
**Release policy:** Keep `main` untouched. Do not merge or flash hardware as part of unattended code changes.
**Storage policy:** SD-card implementation and physical SD validation are the final engineering phase. All other product work must be completed and verified first.

## Non-negotiable product constraints

- The ESP32-2432S024R touchscreen is physically mounted in landscape (horizontal) orientation. All device screens and touch interactions are landscape-first.
- No external/environmental sensors are installed or in scope.
- No on-device free-text keyboard. Owner-authored text is entered in the web/mobile dashboard.
- Device-to-owner communication uses owner-approved, predefined quick actions.
- Single-owner identity and one-device binding are mandatory.
- Remote content/configuration management is separate from firmware OTA.
- A Privacy PIN is an access-control feature, not encryption.
- SD card is intentionally deferred to the last implementation phase.

## Ordered execution plan

### Phase 0 — Baseline and release controls
- [x] Dedicated implementation branch; main remains untouched.
- [x] Cloud Worker, mock-device, and dashboard syntax CI checks green on the current verified baseline.
- [x] Landscape UI specification recorded.
- [x] Product and security constraints documented.
- [ ] Keep a verified commit and CI result for every subsequent phase.

### Phase 1 — Cloud protocol and persistence
- [x] Owner Access JWT verification and single-owner identity flow in code.
- [x] Device-specific credential validation and rotation/revocation flow in code.
- [x] Device/owner WebSocket role separation in code.
- [x] Server-owned quick-action catalog and idempotent device event handling.
- [ ] Finish message lifecycle: durable persistence, delivery/read states, replay, reconnect and duplicate-event handling.
- [ ] Complete owner/device API authorization tests, including negative and cross-owner cases.
- [x] Add versioned owner/device configuration APIs, strict schema validation, optimistic concurrency, durable D1 persistence, offline catch-up reads, and live WebSocket push (Cloud tests added; firmware apply/ACK remains pending).
- [ ] Add OTA manifest, release-channel, compatibility and device update-status APIs.
- [ ] Deploy and verify only after actual Cloudflare D1, Access and secrets are configured.

### Phase 2 — Owner dashboard
- [x] Initial same-origin dashboard shell, owner session check, device provisioning/rotation, message composer/history, WebSocket event handling.
- [ ] Complete Interactive Inbox, Memory Timeline, message reactions and Time Capsule.
- [x] Add dashboard controls for lighting mode/preset/custom RGB, brightness, effects, ambient mode, quiet hours, and secret-preview preference; live device application remains a firmware gate.
- [ ] Complete privacy/secret-message controls with accurate security claims.
- [ ] Complete Device Health Center using software/network telemetry only.
- [ ] Complete Ambient Mode and Quiet Hours using manual/time/schedule rules only.
- [ ] Complete OTA management, release status, update history and safe error states.
- [ ] Finish mobile responsiveness, accessibility, empty/loading/error/offline states and logout/session handling.
- [ ] Run dashboard-to-Worker integration tests.

### Phase 3 — Firmware core and application integration (next active phase)
- [ ] Introduce a runtime composition root and explicit application lifecycle.
- [x] Add a transport-independent quick-action outbox service and native test coverage for send failure, retry, persistence, and acceptance-only acknowledgement.\n- [x] Add a dedicated bounded Preferences/NVS blob for the quick-action retry queue and restore it at boot; corrupt queue bytes are preserved.
- [ ] Wire the outbox into the authenticated WebSocket network adapter and validate Cloud acceptance frames before acknowledging queue entries.
- [x] Add a validated device connection configuration and ESP32 CA-verified WSS transport adapter (runtime wiring and production trust material still pending).
- [x] Add a tested inbound-message handler seam that persists idempotently before sending `accepted`; runtime/network wiring remains pending.\n- [x] Add a two-slot LittleFS archive adapter with generation counters, CRC32, staged write/read-back verification, and newest-valid-slot recovery; mount it without auto-formatting during firmware boot. Physical power-loss behavior remains unverified.
- [x] Add bounded inbound Cloud-frame parsing for messages, quick-action acceptance, and versioned configuration commands; configuration is acknowledged only after NVS commit.\n- [ ] Finish end-to-end delivery acknowledgements, reconnect/backoff, heartbeat, sync cursor, and replay wiring.
- [ ] Add reconnect/backoff, heartbeat, sync cursor and idempotent replay behavior.
- [x] Implement NVS Preferences storage for versioned non-secret device settings with a fixed-size CRC-checked record and non-destructive corruption reporting; SD archive remains deferred.
- [ ] Add device credential provisioning/storage with no credential logging.
- [ ] Implement a landscape UI state/navigation model and touch-coordinate transform/calibration interface.\n- [ ] Implement the concrete ILI9341/XPT2046 adapters behind the existing display/touch contracts and keep them covered by mock/native tests; defer physical upload and calibration to Phase 8.
- [ ] Implement RGB output adapter only after matching the verified CYD board pinout and electrical constraints.
- [ ] Add unit and integration tests for queue, reconnect, message dispatch, settings, UI navigation and state recovery.\n- [ ] Verify LittleFS power-cut recovery and filesystem behavior on the physical board before production use.

### Phase 4 — Product features and remote configuration
- [ ] Complete Inbox, Timeline, Reactions and Time Capsule device flows.
- [x] Implement core lighting presets, custom RGB, brightness, steady/breathing/pulse effects, and NVS-backed remote settings.\n- [ ] Complete schedule synchronization and physical RGB output integration.
- [ ] Complete Privacy PIN / Secret Messages behavior without implying encryption.
- [ ] Complete Device Health Center telemetry and health reporting.
- [ ] Complete Ambient Mode and Quiet Hours.
- [ ] Complete two-way communication end to end with stable IDs, acknowledgements and replay.
- [ ] Complete remote configuration versioning, validation, atomic apply, rollback and offline catch-up.
- [ ] Add contract tests across dashboard, Worker and firmware protocol versions.

### Phase 5 — Secure firmware OTA
- [ ] Signed firmware manifest and image authenticity verification.
- [ ] Image integrity, board identity, firmware version and partition compatibility checks.
- [ ] Safe staging and power/charging preconditions.
- [ ] Update progress and failure reporting.
- [ ] Post-boot health confirmation, rollback and recovery tests.
- [ ] Test malicious, truncated, incompatible, interrupted and replayed update cases.
- [ ] Keep OTA distinct from content/configuration updates.

### Phase 6 — Pre-SD software verification and release candidate
- [ ] Run all native firmware tests and target compile checks.
- [ ] Run Cloud Worker and dashboard tests on the exact release commit.
- [ ] Run protocol contract and end-to-end tests using a mock device.
- [ ] Complete the landscape UI model, renderer contract, display adapter, touch driver interface, and calibration workflow in code; use mock surfaces and synthetic touch samples for automated tests.
- [ ] Compile the complete firmware with display/touch support, but do not upload it to the physical board yet.
- [ ] Validate Wi-Fi reconnect, message delivery, quick actions, lighting and telemetry through software integration tests and serial/headless diagnostics where available.
- [ ] Close critical/high security findings and document rollback/recovery.
- [ ] Freeze and tag a pre-SD software release candidate. Do not claim production readiness yet.

### Phase 7 — SD card (final implementation phase)
- [ ] Confirm the actual SD module/card and electrical interface on the device.
- [ ] Implement SD-backed archive adapter behind the existing storage interface.
- [ ] Add bounded archive/index layout, schema versioning, checksums and atomic/recoverable writes.
- [ ] Add mount failure, missing card, corrupt archive, full card, removal and reinsertion handling.
- [ ] Migrate/reconcile locally queued messages without deleting data after failed sync.
- [ ] Test restart recovery, interrupted writes, archive pagination and long-running wear behavior.
- [ ] Integrate SD status into Device Health Center.
- [ ] Run physical SD end-to-end tests and update release evidence.

### Phase 8 — Final physical display/touch release (last board upload)
- [ ] Confirm all cloud, dashboard, protocol, firmware-core, storage, OTA, security, and non-display hardware gates are complete before this phase begins.
- [ ] Review the exact release commit and confirm all CI checks and build artifacts are green.
- [ ] Use the previously compiled diagnostic probe only if needed to collect final raw touch calibration evidence; do not treat probe success as product readiness.
- [ ] Integrate the measured touch calibration values and verified display orientation into the final release configuration.
- [ ] Build and checksum the final firmware on the exact release commit.
- [ ] Upload the final integrated firmware to the physical board as the final planned firmware upload; do not erase or reformat flash.
- [ ] Verify display rendering, touch navigation, SD/display coexistence, boot recovery, and the complete owner↔cloud↔device flows on the actual hardware.
- [ ] If any final physical test fails, return to software development and CI; do not declare release complete or bypass the failed gate.
- [ ] Publish the final release evidence and rollback/recovery instructions.

## External gates that code changes cannot complete alone

Production Cloudflare deployment requires the real account, domain, D1 database ID, Access application/AUD values and secrets. These must never be invented or committed. Physical display/touch, electrical output, power and SD behavior require the actual board and hardware. No source-code or CI result alone can certify these gates.

## Definition of done

SMART HEART is production-ready only when all applicable phases pass on the exact release commit, production Cloudflare configuration is verified, physical hardware tests pass, SD recovery is demonstrated, OTA authenticity/rollback is proven, and release/rollback documentation is complete.


## Zero-cost and final-product engineering policy

- The project is developed and deployed using free plans and open-source tools wherever feasible.
- Before adopting any hosted service, library, CI runner, domain, storage product or deployment feature, record its free-tier limits, quotas, retention rules and any likely paid trigger.
- Do not enable billing, paid upgrades, paid add-ons or usage-based services without explicit owner approval.
- Prefer local development, reproducible builds, automated tests and open formats to reduce vendor lock-in.
- Free-tier constraints must not justify insecure TLS, weak authentication, disabled validation, skipped backups or misleading readiness claims.
- If a free-tier limit blocks a required production capability, document the constraint and evaluate a genuinely free alternative before proposing a paid option.
- Treat the current implementation as the intended final product architecture. Temporary test doubles may exist only in tests; production paths must use real implementations and must not be marked complete until verified.
- Every feature must have acceptance criteria, automated tests where practical, security and failure-path review, documentation, and evidence from the exact commit.
- Distinguish code-complete, CI-verified, locally verified, cloud-deployed and physically verified states. Never collapse these into a single "done" status.

## Current verified execution checkpoint — 2026-12-20

- [x] Commit `786e8d9a13676fa506868097adffdae4ded3d780` is on `codex/connected-memory-implementation`.
- [x] GitHub Actions run `50549182423` ("ESP32 PlatformIO Build", run 7) completed with conclusion `success` for that commit.
- [ ] Owner-local PlatformIO build confirmation is still pending.
- [ ] Runtime composition, Wi-Fi provisioning, secure NVS credential storage, inbound frame parsing, authenticated quick-action acceptance handling and durable non-SD message storage remain unimplemented integration work.
- [ ] No physical firmware flash or production Cloud deployment has been performed by this checkpoint.

## Immediate next implementation sequence

1. Define and test a strict, bounded protocol-frame decoder/dispatcher against the existing Cloud Worker message, acknowledgement and quick-action-acceptance schemas.
2. Add a production-intended non-SD persistent storage adapter using the ESP32 filesystem/NVS capabilities, with atomic replacement, schema versioning and recovery tests.
3. Add secure device configuration provisioning and storage without logging or committing credentials; keep CA trust material explicit and verifiable.
4. Compose Wi-Fi, WSS transport, protocol dispatcher, durable inbound store and outbound queue into a non-blocking runtime with reconnect and replay behavior.
5. Add cross-layer contract tests against the Worker protocol before enabling physical transmission.
6. Keep the SD archive implementation deferred to Phase 7 as specified above.


### Owner-local build evidence — 2026-12-20

- [x] Owner ran `pio run -e esp32dev` from the `firmware` directory after pulling commit `ff7444c5e1a6bf0183a5cf766445d370fe070a4e`.
- [x] Clean incremental PlatformIO build completed successfully in 3.08 seconds.
- [x] Firmware image size: 293,009 bytes (22.4% of the configured 1,310,720-byte application partition).
- [x] Static RAM reported by PlatformIO: 23,352 bytes (7.1% of 327,680 bytes).
- [x] First dependency-installing build completed successfully in 94.66 seconds after installing pinned `links2004/WebSockets@2.4.1`.
- [ ] A non-fatal deprecation warning originates in the third-party WebSockets library's server source (`NetworkServer::available()`); no application compile error was reported. Review dependency compatibility before changing the pinned version.
- [ ] These results prove compilation only. No firmware upload, physical runtime, Wi-Fi association, TLS handshake, WebSocket session, or Cloud message exchange has been performed.

## Implementation evidence checkpoint — 2026-12-22

The following changes were completed after the 2026-12-20 checkpoint. These are software/CI results only; they do not satisfy physical, provisioning, or production deployment gates.

- [x] PR #30 — Owner-authenticated Device Health Center: live device/owner WebSocket session counts and last authenticated activity are exposed to the owner dashboard. No battery, sensor, or other unobserved hardware telemetry is inferred.
- [x] PR #31 — Memory Timeline local search and delivery/source filters. Search covers message content, sender, and delivery metadata; filters do not mutate delivery/read state.
- [x] PR #32 — Quick-action outbox retry gate clears after observing an empty queue, so a newly queued action can dispatch on the next loop. A successful socket send still does not remove the durable item; only the matching Cloud acceptance ACK does.
- [x] PR #34 — Owner dashboard refreshes messages, health, configuration, and Time Capsules whenever the WebSocket opens or reconnects, reconciling events missed while offline.
- [ ] PR #33 — Protocol integer overflow hardening: pre-multiplication uint32 bounds checking and a regression case for oversized decimal values. Native test workflows have passed; the ESP32 target build is still pending at this checkpoint.

### Explicitly unchanged release blockers

- Firmware main.cpp still does not start Wi-Fi or the WebSocket session. This remains intentionally fail-closed until device credential provisioning/storage and trusted CA provisioning are implemented and verified.
- No device credential has been provisioned to the physical board, and no production Cloudflare D1/Access configuration or deployment has been performed.
- The dashboard and Worker have software implementations for the Inbox/Timeline, reactions, Time Capsules, health and remote settings, but browser accessibility/responsiveness and physical device end-to-end behavior remain unverified.
- Concrete display/touch and RGB adapters are not initialized in the production runtime. Do not upload display-enabled firmware before Phase 8.
- The SD slot was physically probed successfully, but the production SD archive adapter, recovery tests, and SD/display coexistence remain incomplete.
- Secure OTA remains unimplemented. A firmware build artifact is not an OTA release.
- The local Windows worktree has not been modified by these GitHub-side changes. Pull/merge work to the PC must wait until the software candidate is accepted; physical screen firmware upload remains the last planned board upload.

