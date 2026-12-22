# SMART HEART — Current Engineering Status

**Checkpoint:** 2026-12-22  
**Repository:** `Mina-Adel-dot/SMART-HEART`  
**Main at checkpoint:** `8af8a28daf6f5593fb3c04c7fb2c8dd1fbb29521`  
**Release decision:** Not production-ready. No firmware upload or Cloud deployment has been performed.

Use this checkpoint as the current status; older phase documents and READMEs may lag.

## Recently merged

- **PR #54 — Secure Device Provisioning Design:** fail-closed credential-provisioning architecture and explicit irreversible-operation approval gates.
- **PR #55 — Connection readiness policy:** connection readiness requires protected-store readiness, verified security lifecycle and valid configuration. No network startup is enabled.
- **PR #56 — Build toolchain pin:** PlatformIO pins Espressif32 platform `9.0.0`, based on the last previously successful CI resolution (Arduino-ESP32 4.0.0 / ESP-IDF 6.1.1). New builds after the pin have not produced verified artifacts.
- **PR #57 — Provisioning transaction coordinator:** validates the connection record, requires a verified lifecycle before writes, then requires protected-store commit and exact readback before returning Ready. This is orchestration only; no concrete ESP32 protected store or USB provisioning transport exists yet.
- **PR #58 — ESP32 NVS protection semantics:** renames `AuthenticatedReady` to `ProtectedReady`, documents the original ESP32 HMAC limitation and XTS-AES NVS semantics, adds Wi-Fi SSID/passphrase validation and exact readback comparison, and records a non-activated 4 MB partition candidate. No eFuse, partition, Secure Boot or network changes were made.

## Validation status

- The two new native provisioning/configuration test targets compiled with `g++ -std=c++11 -Wall -Wextra -Werror` and passed locally from the merged source snapshot.
- The latest mainline GitHub Actions runs for native tests, core validation and PlatformIO all fail before runner assignment: `runner_id: 0`, empty runner name and no steps. The source test/build commands therefore did not execute. This is a runner-assignment/startup failure, not a reported C++ assertion or compiler diagnostic. Full repository CI and PlatformIO artifact validation remain unverified.

## Implemented in source / CI scope

- Cloud owner/device authorization, credential rotation/revocation, role-separated WebSockets, message endpoints, Time Capsules, reactions, versioned remote configuration, Device Health and dashboard assets.
- Dashboard owner session, device management, message composer/history, Memory Timeline search/filters, reactions, Time Capsules, lighting/ambient/quiet-hours settings, privacy-preview preference and Device Health.
- Firmware protocol/core: bounded message codecs/archive, idempotent inbound persistence, strict ACK dispatch, durable quick-action outbox, versioned configuration, LittleFS two-slot archive, landscape UI model/renderer, touch calibration/navigation, CYD display/touch adapters and onboard RGB output.
- Native test suite and generic ESP32 PlatformIO compile workflow are present. A prior PlatformIO artifact succeeded before the latest provisioning changes; the latest mainline build is not verified.

## Still blocked or incomplete

1. **Concrete secure device provisioning:** no protected ESP32 credential store, no approved persistent USB/serial provisioning transport, and no owner-issued device credential currently provisioned. The runtime configuration now validates Wi-Fi SSID/passphrase bounds, but ordinary Preferences NVS remains unacceptable for long-lived secrets. Wi-Fi and WSS startup remain disabled.
2. **Security lifecycle and partition design:** the fitted ESP32-D0WD-V3 rev 3.1 lacks the HMAC peripheral path for NVS key protection. A reviewed 4 MB partition layout and Flash Encryption lifecycle are required for the built-in NVS encryption scheme. Secure Boot and OTA compatibility must be designed together. No eFuse or partition change has been authorized or performed.
3. **Full connected runtime:** reconnect/backoff, heartbeat, sync cursor, replay and end-to-end owner↔device message lifecycle need integrated tests after provisioning is implemented.
4. **SD archive integration:** physical SD mount and basic read/write were verified, but the production archive adapter is not selected in runtime. Sustained operation, corruption/power-loss recovery and SD/display SPI coexistence remain unverified.
5. **Secure OTA:** signed manifest/image verification, compatibility checks, safe staging, post-boot confirmation and rollback are not implemented.
6. **Remaining product UI:** device-side reactions, Time Capsule flows, Privacy PIN/Secret Messages and full dashboard privacy/OTA workflows remain incomplete. Privacy-preview preference is not encryption.
7. **Physical hardware validation:** display controller/pin map, touch pressure/calibration, NVS calibration persistence, onboard RGB PWM, SD/display coexistence, power behavior and end-to-end device flows need the actual board.
8. **Cloud deployment:** production D1 ID/migrations, Cloudflare Access AUD/domain, secrets, owner bootstrap and live authorization checks require owner account configuration.

## Board upload order — unchanged

- Do not erase flash, format SD, repartition storage, enable eFuses or deploy production Cloud resources as unattended work.
- Complete software/security/Cloud/OTA/storage gates first.
- Perform non-display hardware diagnostics only when the board is available and exact wiring is confirmed.
- **The integrated display-enabled firmware upload remains the final planned board upload.**
- A successful CI compile never proves physical peripheral operation or production readiness.

## Next engineering order

1. Resolve GitHub Actions runner assignment (`runner_id: 0`) and obtain green native, core-validation and PlatformIO runs.
2. Design the exact 4 MB partition/Flash Encryption/Secure Boot/OTA lifecycle and recovery process; do not execute eFuse operations without explicit approval.
3. Implement the concrete protected credential store and persistent provisioning transport, then test rotation/reset/recovery.
4. Integrate and verify the connected runtime and message lifecycle.
5. Implement secure OTA and remaining privacy/device flows.
6. Integrate SD archive in the final storage phase and test recovery.
7. Run exact release-candidate CI, security review and Cloud integration tests.
8. Only then perform the final display-enabled board upload and physical acceptance.
