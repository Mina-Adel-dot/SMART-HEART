# SMART HEART — Compatibility & Integration Audit Report

- **Timestamp:** 2026-12-22T00:51:00+02:00 (2026-12-21T22:51:00Z)
- **Repository:** `D:\SMART-HEART\connected-memory`
- **Overall Status:** **PASS WITH BLOCKERS**
- **Deployment / Flashing / Credential Activity:** **NONE** (no deploy, publish, flash, erase, repartition, eFuse change, or credential rotation occurred)

---

## 1. Executive Summary

All local, safe software checks across protocol schemas, Cloud Worker, owner web dashboard, mock-device simulator, firmware native core tests (23/23 under `/W4 /WX`), and both PlatformIO firmware environments (`esp32dev` and `esp32dev-idf`) **pass**.

During cross-layer contract auditing, a **Critical/High breaking schema mismatch** was discovered and repaired: `cloud/worker` and `web-app/public/app.js` require `"schemaVersion": 1` inside `command.config.payload.config` (4 top-level keys), while firmware's `DeviceProtocolDispatcher` (`parseDeviceConfiguration`) enforced exactly 3 keys (`lighting`, `ambient`, `privacy`) and therefore deterministically rejected every real Cloud Worker `command.config` frame with `invalid_configuration`. Both test suites had passed in isolation because the firmware unit test omitted `schemaVersion` inside `config`. Two protocol documentation drifts were also corrected, and 7 cross-layer contract tests were added in `cloud/worker/test/contract.test.ts`.

The project is **not production-ready** and remains **PASS WITH BLOCKERS** due to:
1. Live simulator ↔ local Worker end-to-end execution blocked (no local `.dev.vars`, no local `DEVICE_TOKEN`, placeholder D1 `database_id`, no local Cloudflare Access JWT issuer).
2. Firmware networking intentionally fail-closed until secure provisioning (Wi-Fi credentials, device bearer credential, endpoint, CA trust) is implemented and reviewed.
3. Physical hardware validation not yet performed on the ESP32-2432S024R HW-950 CYD board.
4. Remaining unapplied firmware/storage/UI integration items detailed below.

---

## 2. Branch, Commit, and Working Tree Preservation

- **Branch:** `main...origin/main`
- **HEAD Commit:** `5d861a1` (`docs(firmware): link local board checklist`)
- **Recent Commits (read-only):** `5d861a1`, `ffd281e`, `b9e29a1`, `7658ef6`, `dd2a4d6`, `e310e51`, `f9f5a84`, `e59e969`, `0b10405`, `8a45acc`
- **Pre-existing user modifications preserved intact (not overwritten, reset, stashed, or committed):**
  - Tracked modified: `firmware/platformio.ini`, `firmware/src/main.cpp`, `firmware/src/persistent_message_store.cpp`, `firmware/tests/CMakeLists.txt`, `firmware/tests/persistent_message_store_test.cpp`
  - Untracked: `firmware/CMakeLists.txt`, `firmware/src/CMakeLists.txt`, `firmware/partitions.csv`, `firmware/dependencies.lock`, `firmware/sdkconfig.esp32dev-idf`, `firmware/include/smart_heart/archive_file_system.hpp`, `firmware/include/smart_heart/dual_slot_archive_storage.hpp`, `firmware/src/dual_slot_archive_storage.cpp`, `firmware/tests/dual_slot_archive_storage_test.cpp`, `firmware/managed_components/`, backup files (`*.backup*`, `*.bak`, `*.old`), and build logs (`firmware/build-*.log`).
- **Environment variable presence (values redacted):**
  - `DEVICE_TOKEN`: MISSING
  - `CLOUDFLARE_API_TOKEN`: MISSING
  - `CLOUDFLARE_ACCOUNT_ID`: MISSING
  - `OWNER_TOKEN`: MISSING
  - `SMART_HEART_ENV`: MISSING
- **Secret/config files detected (names only; no contents printed):**
  - `cloud/worker/.dev.vars.example` (no `.dev.vars` present)
  - `cloud/worker/wrangler.toml` (placeholder `database_id = 00000000-0000-0000-0000-000000000000`)

---

## 3. Toolchain Versions and Environments

| Tool | Version / Path |
|---|---|
| OS / Shell | Windows, PowerShell 5.1 |
| Git | `2.55.0.windows.5` (`C:\Program Files\Git\cmd\git.exe`) |
| Node.js | `v24.21.0` (`C:\Program Files\nodejs\node.exe`) |
| npm | `11.19.0` (`npm.cmd`) |
| Python | `3.13.2` (`python`) |
| PlatformIO Core | `6.2.0` (`pio`) |
| Wrangler | `4.171.1` (local devDependency via `npx.cmd wrangler`, not in global PATH) |
| Visual Studio / MSVC | VS 2022 Community, MSVC `19.44.35226.0`, Windows SDK `10.0.26100.0` |
| CMake | `C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe` (not in PATH) |
| CTest | `C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe` (not in PATH) |
| Firmware Platform | `espressif32 @ 9.0.0`, Arduino-ESP32 `4.0.0`, ESP-IDF `6.1.1` (for `esp32dev-idf`) |
| Firmware Target | Generic `board = esp32dev` (ESP32 240 MHz, 320 KB RAM, 4 MB Flash) — not a dedicated HW-950 CYD board definition |

---

## 4. Test Matrix

| Component | Command | Result | Exit Code | Count / Evidence |
|---|---|---|---|---|
| Protocol Schemas | `python scripts/validate_protocol.py` | PASS | 0 | 5/5 JSON schemas valid (`device-status`, `media-manifest`, `message`, `mood`, `pulse`) |
| Cloud Worker Typecheck | `npm.cmd run typecheck` (`cloud/worker`) | PASS | 0 | 0 TypeScript errors |
| Cloud Worker Tests (baseline) | `npm.cmd test` (`cloud/worker`) | PASS | 0 | 3 files, 38/38 passed (`security`, `worker`, `websocket`) |
| Cloud Worker Tests (with contract tests) | `npm.cmd test` (`cloud/worker`) | PASS | 0 | 4 files, 45/45 passed (includes new `contract.test.ts`, 7 tests) |
| Wrangler Dry-Run | `npx.cmd wrangler deploy --dry-run` (scratch outdir) | PASS | 0 | 51.34 KiB / gzip 10.95 KiB; bindings `DEVICE_ROOMS`, `DB`, `ASSETS` |
| Web Dashboard Syntax | `node --check web-app/public/app.js` | PASS | 0 | 0 syntax errors |
| Web Dashboard Static Audit | Inline Python audit (assets, DOM sinks, IDs, CSS vars, a11y) | PASS | 0 | 0 missing assets, 0 unsafe sinks, 0 missing/dup IDs, 0 undefined CSS vars, 3 `@media` queries |
| Mock Device Syntax & Deps | `npm.cmd ls --depth=0` & `node --check src/device.js` | PASS | 0 | `ws@8.23.1`, 0 syntax errors |
| Mock Device Live E2E | N/A (requires local Worker + `DEVICE_TOKEN`) | BLOCKED | — | No `DEVICE_TOKEN`, no `.dev.vars`, placeholder D1 ID |
| Firmware Native Tests (baseline) | CMake VS 2022 Debug + CTest (`scratch/fw-native-build`) | PASS | 0 | 23/23 passed, `/W4 /WX`, 1.27 s |
| Firmware Native Dispatcher (post-fix) | CMake build `device_protocol_dispatcher_test` + CTest `-R` | PASS | 0 | 1/1 passed (new regression cases verified) |
| Firmware Native Tests (checkpoint) | CTest full suite (`-C Debug --output-on-failure`) | PASS | 0 | 23/23 passed, 0.36 s |
| Firmware Compile `esp32dev` (CI env) | `pio run -d firmware -e esp32dev` | PASS | 0 | RAM 28,460/327,680 (8.7%), Flash 668,916/1,310,720 (51.0%); 3rd-party deprecation warning in `WebSockets@2.4.1` |
| Firmware Compile `esp32dev-idf` (baseline) | `pio run -d firmware -e esp32dev-idf` | PASS | 0 | RAM 20,516/327,680 (6.3%), Flash 624,713/1,048,576 (59.6%) |
| Firmware Compile `esp32dev-idf` (post-fix) | `pio run -d firmware -e esp32dev-idf` | PASS | 0 | RAM 20,516/327,680 (6.3%), Flash 624,709/1,048,576 (59.6%) |
| Git Diff Hygiene | `git diff --check` | PASS | 0 | 0 whitespace/conflict errors (LF/CRLF notices only) |
| Physical Hardware Tests | N/A | BLOCKED | — | Board not available during this audit |

---

## 5. Cross-Component Contract Matrix

| Contract | Producer / Consumer | Route / Frame | Schema / Auth | Status |
|---|---|---|---|---|
| Health check | Public → Cloud | `GET /health` | Unauthenticated; `{ service, status, protocolVersion: 1 }` | MATCH |
| Owner identity & bootstrap | Web → Cloud | `POST /api/v1/auth/bootstrap`, `GET /api/v1/auth/me` | Cloudflare Access RS256 JWT + same-origin write guard | MATCH |
| Device registration / rotate / revoke | Web → Cloud | `POST /api/v1/devices`, `.../credential/rotate`, `.../revoke` | Owner Access JWT + same-origin; returns 64-hex token once, stores SHA-256 hash | MATCH |
| Message submit & history | Web → Cloud | `POST/GET /api/v1/devices/{id}/messages` | Owner Access JWT + `Idempotency-Key` UUID; `content` <= 2000 UTF-16 units | MATCH (see DEF-006 note on JSON escaping) |
| Message delivery | Cloud → Firmware / Sim | WS `/ws/device/devices/{id}` → `command.message` | Bearer token; `schemaVersion: 1`, `eventId`, `deviceId`, `messageId`, `createdAt`, `sender?`, `content`, `delivery` | MATCH |
| Message ACK | Firmware / Sim → Cloud | `ack` → `message.acknowledged` (to Web) | `schemaVersion: 1`, `eventId`, `deviceId`, `receivedAt`, `status` (`accepted`/`rejected`/`applied`/`failed`), `errorCode?` | MATCH |
| Quick-action catalog | Firmware → Cloud | `GET /api/devices/{id}/quick-actions` | Device bearer; 5 IDs, `catalogVersion: 1` (exact match with `quick_action_queue.cpp`) | MATCH |
| Quick-action event & accept | Firmware / Sim → Cloud → Web | `device.quick_action` → `device.quick_action.accepted` + `device.message.created` | Exact 5 IDs, `catalogVersion: 1`, UUID `eventId`; durable replay deduplicated | MATCH (mock device ignores `schemaVersion`/`messageId` fields on accept) |
| Message reactions | Web → Cloud → Web WS | `PUT /api/v1/devices/{id}/messages/{msgId}/reaction` → `message.reaction.updated` | Owner Access JWT; enum `heart`/`love`/`hug`/`kiss`/`sparkles` or `null` | MATCH |
| Time Capsules | Web → Cloud | `GET/POST /api/v1/devices/{id}/time-capsules` | Owner Access JWT; sealed until `unlockAt` (canonical ISO UTC) | MATCH (cloud/web only; no firmware surface yet) |
| Device config read/write | Web → Cloud / Firmware → Cloud | `GET/PUT /api/v1/devices/{id}/config`, `GET /api/devices/{id}/config` | Optimistic concurrency (`expectedVersion`), 4-key `config` with `schemaVersion: 1` | MATCH |
| Live config push (`command.config`) | Cloud → Firmware | `command.config` → `config.ack` → `device.configuration.acknowledged` | **WAS MISMATCH** (Cloud sent 4 keys incl. `schemaVersion: 1`, firmware required 3 keys) | **FIXED (DEF-001)** |
| Mock device WS URL & auth | Simulator → Cloud | `ws://.../ws/device/devices/{id}` + `Authorization: Bearer <token>` | Matches Worker route & bearer regex | MATCH |
| Mock device `command.config` | Cloud → Simulator | `command.config` | Simulator logs event type only; does not ACK config | PARTIAL (DEF-008) |
| Legacy `pulse.schema.json` vs `device-config.ts` | Protocol Schema vs Cloud/FW | `brightness` / `color` | `pulse.schema.json`: `brightness` 0–255 & hex `#RRGGBB`; `device-config`: `brightness` 0–100 & `{red,green,blue}` | DIVERGENCE (separate schemas, documented as DEF-009) |

---

## 6. Defects Found

| ID | Severity | Area | Root Cause & Evidence | Status |
|---|---|---|---|---|
| DEF-001 | **Critical** | Firmware ↔ Cloud (`command.config`) | `firmware/src/device_protocol_dispatcher.cpp:334` checked `hasExactMembers(..., 3)` (`lighting`, `ambient`, `privacy`) while `cloud/worker/src/device-config.ts:59` and `web-app/public/app.js:225` require `"schemaVersion": 1` (4 keys). Firmware unit test omitted `schemaVersion`, hiding the break. Every real Cloud `command.config` would be rejected as `invalid_configuration`. | **FIXED** + regression tests added |
| DEF-002 | Medium | Docs (`DEVICE-QUICK-ACTIONS-V1.md`) | Line 114 referenced `GET /api/devices/{deviceId}/messages` (returns 404; verified in `security.test.ts`). Actual owner route is `GET /api/v1/devices/{deviceId}/messages`. | **FIXED** |
| DEF-003 | Medium | Docs (`DEVICE-CONFIGURATION-V1.md`) | Stated `config` had "exactly three top-level sections" without documenting required `schemaVersion: 1`. | **FIXED** |
| DEF-004 | Medium | Firmware build parity | Untracked `firmware/src/dual_slot_archive_storage.cpp` is compiled by `esp32dev` (Arduino glob) and native tests, but omitted from `firmware/src/CMakeLists.txt` (`esp32dev-idf`) and not wired into `main.cpp` (still uses `LittleFsArchiveStorage`). | Open (pre-existing untracked WIP; not modified) |
| DEF-005 | Medium | Firmware archive size limit mismatch | `firmware/src/archive_codec.cpp:11` caps encoded archives at `180000` bytes while both `littlefs_archive_storage.cpp:18` and `dual_slot_archive_storage.cpp:18` cap payloads at `64 * 1024` (65,536 bytes). Large valid archives fail on `write()`. | Open (requires storage budget decision) |
| DEF-006 | Low/Medium | Cloud ↔ Firmware frame size edge case | Cloud checks `content.length <= 2000` (UTF-16 code units). Normal BMP/emoji text stays <= ~6,200 UTF-8 bytes (fits under firmware's 8,192-byte frame limit), but 2,000 control characters (`\u0001`) expand 6x when JSON-escaped (>12 KB), exceeding both Cloud's `MAX_WEBSOCKET_FRAME_BYTES` and firmware's `kMaximumFrameBytes = 8192`. | Open (recommended byte-length guard in `device-room.ts`) |
| DEF-007 | Low/Medium | Firmware runtime config apply | `main.cpp` applies `configurationManager.configuration()` to `lightingController` only during `initialize()`, not after a live `command.config` arrives in `handleWebSocketEvent()`. Ambient/quiet-hours/privacy flags are not yet wired to runtime behavior. | Open (hardware/runtime integration backlog) |
| DEF-008 | Low | Simulator completeness | `simulator/mock-device/src/device.js` does not handle/ACK `command.config`, keeps dedupe state only in memory, and does not validate all fields of `device.quick_action.accepted`. | Open |
| DEF-009 | Low | Protocol schema consistency | `protocol/schemas/pulse.schema.json` uses `brightness: 0..255` and hex `#RRGGBB`, whereas `device-config.ts` / firmware use `brightness: 0..100` and `{red, green, blue}`. | Open (document/reconcile before using `pulse` schema) |
| DEF-010 | Low | Web dashboard resilience | In `web-app/public/app.js`: (a) `selectDevice` awaits `loadMessages()` without `try/catch`, so a transient failure prevents `loadConfiguration()`, `loadCapsules()`, and `connectSocket()` from running; (b) `capsule-form` calls `new Date(localUnlock).toISOString()` before `try/catch`; (c) `device.last_seen_at` only updates on HTTP/WS handshake (`auth.ts:148`), not on active WS traffic, so an idle connected device shows "Not recently seen" after 120 s. | Open |
| DEF-011 | Low | Firmware PlatformIO config & CI drift | `platformio.ini` pins `espressif32 @ 9.0.0` in `esp32dev-idf` but leaves `esp32dev` unpinned; CI installs `platformio==6.1.18` (local is `6.2.0`) and only compiles `esp32dev`. `board_build.partitions = partitions.csv` is not set in `platformio.ini`, so `esp32dev-idf` size report shows 1,048,576 B default even though `sdkconfig.esp32dev-idf` selects custom `partitions.csv`. Third-party `links2004/WebSockets@2.4.1` emits a deprecation warning for `NetworkServer::available()` on Arduino-ESP32 4.0.0. | Open |
| DEF-012 | Info | Hardware spec conflict | `SMART_HEART_Project_Spec.md.txt` (Rev 1.0, referenced in docs; not present in repo) conflicts with the current ESP32-2432S024R HW-950 CYD baseline (DevKit V1/ST7789/potentiometer vs integrated CYD, XPT2046, active-low RGB GPIO4/16/17, LDR GPIO34, microSD SPI CS=5/MOSI=23/MISO=19/SCK=18). Current repo docs and code correctly follow the HW-950 CYD baseline. | Recorded |

---

## 7. Repairs Made

1. **`firmware/src/device_protocol_dispatcher.cpp`** — Updated `parseDeviceConfiguration` to require exact 4 root members (`schemaVersion`, `lighting`, `ambient`, `privacy`) and verify `schemaVersion == 1`. No validation or safety check weakened.
2. **`firmware/tests/device_protocol_dispatcher_test.cpp`** — Updated `configCommand` fixture to include `"schemaVersion": 1` (matching real Cloud Worker output) and added 3 negative regression tests (missing `schemaVersion`, wrong `schemaVersion: 2`, unexpected `privacy.pin`).
3. **`docs/protocol/DEVICE-CONFIGURATION-V1.md`** — Documented `schemaVersion: 1` as part of the 4-key configuration document.
4. **`docs/protocol/DEVICE-QUICK-ACTIONS-V1.md`** — Fixed owner message history endpoint from `/api/devices/{deviceId}/messages` to `/api/v1/devices/{deviceId}/messages`.
5. **`cloud/worker/test/contract.test.ts`** (new) — Added 7 deterministic local-only cross-layer contract tests covering owner/device auth separation across HTTP & WS, device-scoped isolation, quick-action catalog parity, `command.config` 4-key contract shape, rejected/conflicting `config.ack` semantics, ignoring device frames from owner WS clients, and the UTF-8 BMP/emoji message frame-size boundary.

All affected suites were rerun and passed (`device_protocol_dispatcher` + full 23/23 CTest, 45/45 Vitest + `tsc --noEmit`, `esp32dev-idf` rebuild).

---

## 8. Feature Implementation Status

| Feature | Status | Evidence |
|---|---|---|
| Owner auth (Cloudflare Access JWT + D1 binding) | **Implemented (software verified)** | `cloud/worker/src/auth.ts`, `security.test.ts`, `contract.test.ts` |
| Device bearer auth, rotation, revocation | **Implemented (software verified)** | `index.ts`, `auth.ts`, `worker.test.ts`, `websocket.test.ts` |
| Owner ↔ Device messaging + idempotency + replay | **Implemented (software verified)** | `device-room.ts`, `incoming_message_handler.cpp`, `persistent_message_store.cpp` |
| Fixed Quick Actions (5 IDs, v1 catalog, durable outbox) | **Implemented (software verified)** | `device-room.ts`, `quick_action_queue.cpp`, `quick_action_runtime_coordinator.cpp` |
| Remote Device Configuration v1 (versioned, push, ack) | **Implemented (software verified; fixed DEF-001)** | `device-config.ts`, `device_configuration.cpp`, `device_protocol_dispatcher.cpp` |
| Message Reactions (cloud + web live broadcast) | **Implemented (cloud/web software verified)** | `device-room.ts`, `app.js`, `websocket.test.ts` (no firmware UI surface yet) |
| Time Capsules (cloud + web seal/unlock) | **Implemented (cloud/web software verified)** | `index.ts`, `0004_time_capsules.sql`, `app.js` (no firmware UI surface yet) |
| Dual-slot LittleFS archive + fail-closed recovery | **Implemented (native verified; `dual_slot_archive_storage` WIP)** | `littlefs_archive_storage.cpp`, `dual_slot_archive_storage.cpp` |
| Live config apply to lighting/ambient/quiet-hours | **Partial** | Applied only at boot in `main.cpp`; not re-applied on runtime `command.config` |
| Firmware Wi-Fi / Cloud TLS session startup | **Blocked** | Intentionally disabled pending secure credential provisioning & CA trust |
| Display, touch, RGB, LDR, microSD hardware adapters | **Missing / Hardware Pending** | Core UI/lighting/touch logic exists hardware-neutrally; drivers disabled pending pinout verification |
| Out-of-band media pipeline (R2, chunked HTTPS, SHA-256) | **Missing** | Schema exists (`media-manifest.schema.json`); no Worker R2 binding or firmware downloader |
| Privacy PIN local enrollment & verifier | **Missing** | Only `pinEnabled` / `hideSecretMessagePreviews` policy flags exist (not encryption) |
| Secure OTA (signing, auth, rollback, recovery) | **Missing** | `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` not set; no OTA code |
| Advanced dashboard features (search/filter, Lighting Studio, Health Center, OTA UI) | **Missing** | Basic settings/inbox/capsules implemented only |

---

## 9. Security and Reliability Findings

- **Strong existing safeguards preserved:**
  - Strict owner/device auth separation across HTTP and WebSocket routes (verified by `contract.test.ts`).
  - Device-scoped authorization verified; revoked/rotated tokens disconnect active sockets (code `4001`).
  - Same-origin write guard on `/api/v1/*` state-changing requests.
  - No `innerHTML`/`eval`/unsafe DOM sinks in `web-app/public/app.js`.
  - No secrets or message content logged in Cloud Worker or firmware `main.cpp`.
  - Firmware enforces TLS with CA (`beginSslWithCA`), port 443, 64-hex token, fail-closed LittleFS (no auto-format), no Wi-Fi/WS startup without secure provisioning.
  - Strict `/W4 /WX` warnings-as-errors preserved on all 23 native firmware tests.
- **Security/reliability gaps to address before production:**
  - `CONFIG_SECURE_BOOT` and `CONFIG_FLASH_ENCRYPTION_ENABLED` / `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` are currently disabled (expected during pre-hardware dev; must be designed before production).
  - `constantTimeEqual` in `cloud/worker/src/auth.ts:115` returns early on length mismatch (minor).
  - Add encoded JSON byte-length check in `device-room.ts` `createMessage` (DEF-006).
  - Reconcile `archive_codec.cpp` 180 KB limit with storage adapter 64 KB limit (DEF-005).
  - Note: `simulator/mock-device/src/device.js` logs received message content to stdout (acceptable for local dev tool only).

---

## 10. Hardware-Only Validation Still Required (ESP32-2432S024R HW-950 CYD)

Hardware was **not** available during this audit. The following remain **unvalidated physically**:
- TFT display controller identity, SPI pin map, backlight control (GPIO27 suspected — verify), refresh without blocking main loop, and 320×240 landscape rendering.
- XPT2046 resistive touch pins, raw corner calibration bounds, pressure threshold, rotation transform, and edge behavior.
- Onboard active-low RGB indicator (GPIO4/16/17) vs external 15-LED heart driver circuitry, current limiting, and thermal limits.
- LDR reading behavior on GPIO34 (if retained).
- Real Wi-Fi STA association, SNTP UTC sync, TLS certificate validation against Cloudflare endpoint, and reconnect/backoff stability.
- microSD card (CS=5, MOSI=23, MISO=19, SCK=18; previously observed to mount as SDHC) read/write, interrupted-write recovery, wear, and power-loss behavior.
- LittleFS dual-slot persistence & corrupt-slot fail-closed recovery on real flash.
- Battery/charger power-path, boost converter regulation, brownout thresholds, current draw, and thermal soak tests.
- Offline queue/outbox retention across real power cycles and reconnect replay.

---

## 11. Exact Blockers and Next Single Action

| Blocker | One Next Action Needed |
|---|---|
| Live simulator ↔ local Worker E2E | Create local `.dev.vars` (gitignored), configure a local D1 ID / apply migrations, and generate a throwaway local device token via the test/dev flow |
| Firmware Wi-Fi/Cloud activation | Approve and implement the secure credential provisioning & CA trust design (no hardcoded/unencrypted secrets) |
| Physical HW-950 CYD validation | Connect the actual board and complete the verified schematic/continuity checks in `firmware/docs/LOCAL-DEVICE-CHECKLIST.md` |
| Production Cloud deployment | Replace placeholder `database_id` in `cloud/worker/wrangler.toml`, configure Cloudflare Access app & secrets, and obtain explicit owner approval |

---

## 12. Remaining Risks & Recommended Next Work (Priority Order)

1. **P1:** Wire live `command.config` updates in `main.cpp` to update `lightingController` (and ambient/quiet-hours policy) and finalize/integrate `dual_slot_archive_storage.cpp` into `firmware/src/CMakeLists.txt` (DEF-004, DEF-007).
2. **P1:** Add encoded JSON byte-length guard (`<= 8192` bytes) in `cloud/worker/src/device-room.ts` `createMessage` (DEF-006) and update `last_seen_at` periodically on active device WebSocket frames (DEF-010c).
3. **P2:** Align `archive_codec.cpp` max size with LittleFS/dual-slot 64 KB limit (DEF-005).
4. **P2:** Pin `espressif32` and `board_build.partitions` in `firmware/platformio.ini`; add `esp32dev-idf` to CI when local files are finalized and tracked (DEF-011).
5. **P2:** Harden `web-app/public/app.js` `selectDevice` (`try/catch` around `loadMessages`) and `capsule-form` date parsing (DEF-010a/b).
6. **P3:** Extend `simulator/mock-device/src/device.js` to ACK `command.config` and validate `device.quick_action.accepted` fields strictly (DEF-008); reconcile or deprecate `protocol/schemas/pulse.schema.json` (DEF-009).
7. **P3:** Complete secure provisioning, hardware pin verification, SD/media pipeline, Privacy PIN verifier, and signed OTA before any production release claim.

---

## 13. Final `git status --short` and Diff Summary

Modified by this audit (not committed):
- `docs/protocol/DEVICE-CONFIGURATION-V1.md`
- `docs/protocol/DEVICE-QUICK-ACTIONS-V1.md`
- `firmware/src/device_protocol_dispatcher.cpp`
- `firmware/tests/device_protocol_dispatcher_test.cpp`

Added by this audit (not committed):
- `cloud/worker/test/contract.test.ts`
- `reports/compatibility-audit/2026-12-22T00-51-00_compatibility-audit.md`
- `reports/compatibility-audit/2026-12-22T00-51-00_compatibility-audit.json`

Pre-existing tracked diffs (5 files, preserved):
- `firmware/platformio.ini`, `firmware/src/main.cpp`, `firmware/src/persistent_message_store.cpp`, `firmware/tests/CMakeLists.txt`, `firmware/tests/persistent_message_store_test.cpp`

Combined `git diff --stat`: `9 files changed, 140 insertions(+), 11 deletions(-)` (`git diff --check` exited `0`).
