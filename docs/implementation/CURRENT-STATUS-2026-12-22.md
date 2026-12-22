# SMART HEART — Current Engineering Status

**Checkpoint:** 2026-12-22  
**Repository:** `Mina-Adel-dot/SMART-HEART`  
**Main at checkpoint:** `0c78e4c3e98c209423315953e965a6489604cfc2`  
**Release decision:** Not production-ready. No firmware upload or Cloud deployment has been performed.

Use this checkpoint as the current status; older phase documents and READMEs may lag.

## Recently merged

- **PR #54 — Secure Device Provisioning Design:** fail-closed credential-provisioning architecture and explicit irreversible-operation approval gates.
- **PR #55 — Connection readiness policy:** connection readiness requires protected-store readiness, verified security lifecycle and valid configuration. No network startup is enabled.
- **PR #56 — Build toolchain pin:** PlatformIO now pins Espressif32 platform `9.0.0`, based on the last previously successful CI resolution (Arduino-ESP32 4.0.0 / ESP-IDF 6.1.1). The new CI runs after this change have not produced usable job logs or verified build artifacts.
- **PR #57 — Provisioning transaction coordinator:** platform-independent coordinator validates configuration, requires a verified lifecycle before writes, then requires store commit and exact readback before returning Ready. This is orchestration only; there is no concrete protected ESP32 store or USB provisioning transport yet.

## Pending review

- **PR #58 — ESP32 NVS protection semantics:** renames `AuthenticatedReady` to `ProtectedReady` to avoid implying AEAD; documents the classic ESP32 HMAC limitation, XTS-AES NVS semantics, and the built-in Flash Encryption / encrypted `nvs_keys` requirement. It also adds bounded Wi-Fi SSID/passphrase validation to the connection record, checks Wi-Fi fields during protected-store readback comparison, and records a non-activated 4 MB partition candidate. No eFuse, partition, Secure Boot or network changes are included.
- PR #58 CI jobs fail within seconds with `runner_id: 0`, an empty runner name, and no steps. The source test/build commands therefore did not execute; this is a runner-assignment/startup failure, not a reported C++ assertion or compiler diagnostic. Separately, the two new native provisioning/configuration test targets were compiled with `g++ -std=c++11 -Wall -Wextra -Werror` and executed locally from the current source snapshot; both passed. The full repository CI remains unverified, and the exact runner service/account cause remains unknown.

## Implemented in source / CI scope

- Cloud owner/device authorization, credential rotation/revocation, role-separated WebSockets, message endpoints, Time Capsules, reactions, versioned remote configuration, Device Health and dashboard assets.
- Dashboard owner session, device management, message composer/history, Memory Timeline search/filters, reactions, Time Capsules, lighting/ambient/quiet-hours settings, privacy-preview preference and Device Health.
- Firmware protocol/core: bounded message codecs/archive, idempotent inbound persistence, strict ACK dispatch, durable quick-action outbox, versioned configuration, LittleFS two-slot archive, landscape UI model/renderer, touch calibration/navigation, CYD display/touch adapters and onboard RGB output.
- Native test suite and generic ESP32 PlatformIO compile workflow are present. A prior PlatformIO build artifact succeeded before the latest provisioning changes; latest mainline/recent PR builds are not verified.

## Still blocked or incomplete

1. **Concrete secure device provisioning:** no protected ESP32 credential store, no approved persistent USB/serial provisioning transport, and no owner-issued device credential currently provisioned. Ordinary Preferences NVS remains unacceptable for long-lived secrets. Wi-Fi and WSS startup remain disabled.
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

1. Resolve the GitHub Actions no-step/no-log failure and obtain green native, core-validation and PlatformIO runs.
2. Complete PR #58 terminology/security corrections.
3. Design the exact 4 MB partition/Flash Encryption/Secure Boot/OTA lifecycle and recovery process; do not execute eFuse operations without explicit approval.
4. Implement the concrete protected credential store and persistent provisioning transport, then test rotation/reset/recovery.
5. Integrate and verify the connected runtime and message lifecycle.
6. Implement secure OTA and remaining privacy/device flows.
7. Integrate SD archive in the final storage phase and test recovery.
8. Run exact release-candidate CI, security review and Cloud integration tests.
9. Only then perform the final display-enabled board upload and physical acceptance.
