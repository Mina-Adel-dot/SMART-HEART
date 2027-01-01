# Device Claim Firmware Integration Gates

Status: **not implemented end-to-end**. This document is a release gate, not a claim that device provisioning is ready.

## Current verified state

- The temporary ESP32 SoftAP portal starts with a per-session WPA2 passphrase.
- The portal currently serves an informational page only. It has no Wi-Fi/setup-code submission endpoint.
- The owner-approved Worker flow is implemented on PR #104 and its automated Worker tests pass.
- The firmware can load a connection record only when ESP-IDF reports Flash Encryption and NVS encryption as active and a NVS-keys partition exists.
- The default `esp32dev` PlatformIO environment does not enable or provision that protected-storage lifecycle. The store deliberately fails closed.
- The normal runtime starts the WebSocket only after loading a protected device identity and observing SNTP synchronization.

## Required implementation sequence

1. **Local phone portal**
   - Add a bounded POST endpoint for SSID, Wi-Fi password, and setup code.
   - Validate input using the existing core validators.
   - Keep Wi-Fi password and setup code in RAM only; never log or echo them.
   - Apply request-size limits, no-store headers, CSRF/origin protections suitable for a local AP, and explicit secret clearing on every exit path.
   - Do not send the Wi-Fi password to the cloud.

2. **Authenticated claim request and poll**
   - Connect STA using `WiFi.persistent(false)`.
   - Implement HTTPS calls to `POST /api/v1/device-claims/request` and `POST /api/v1/device-claims/poll`.
   - Validate server identity using a reviewed trust anchor or a documented pinning/rotation strategy.
   - Do not treat unauthenticated SNTP as trusted time. Establish a secure time bootstrap or use a certificate-validation approach that does not rely on attacker-set wall-clock time.
   - Bound response sizes, reject malformed JSON, enforce request and poll timeouts, and clear the setup code and poll token when the flow ends.
   - Display the comparison phrase and wait for owner approval. Never create a local device identity before the Worker returns the one-time credential.
   - The owner approval request must include the exact comparison phrase in its JSON body. The Worker must reject missing or mismatched phrases before changing request state.

3. **Protected credential storage**
   - Define and review the exact ESP32 module/flash lifecycle, NVS encryption key provisioning, key-partition protection, release-mode policy, and recovery procedure.
   - Provide a reproducible manufacturing/provisioning path and verify it on a sacrificial board first.
   - Do not enable eFuses, Flash Encryption, Secure Boot, erase partitions, or change partition tables as part of ordinary firmware updates.
   - Persist Wi-Fi and device credentials only after the protected lifecycle is independently verified; perform readback and compare before reporting success.
   - Confirm the device credential is never printed, placed in ordinary Preferences, or included in crash diagnostics.

4. **End-to-end verification**
   - Native tests for portal validation, state transitions, timeouts, retries, and secret clearing.
   - Mock HTTPS tests for pending, approved, rejected, expired, malformed, and lost-response paths.
   - ESP32 build and static checks.
   - Hardware test on a recoverable test unit: setup, approval, reconnect, credential rotation/revocation, and power-loss recovery.
   - Verify existing SD archive bytes remain unchanged throughout.

## Release blockers

- No authenticated local portal submission path.
- No device-side implementation of the PR #104 request/poll protocol.
- No secure time bootstrap suitable for TLS certificate validation.
- No approved/provisioned protected NVS and flash lifecycle.
- No end-to-end hardware evidence.

## Deployment rule

Do not merge/deploy the Worker claim-flow change or apply migration `0008_device_claim_requests.sql` until the firmware implementation and end-to-end compatibility tests are complete. The PR intentionally disables legacy `/redeem`; deploying it before the firmware can use the new protocol would strand setup.

No production migration, Worker deployment, firmware flash, eFuse change, partition change, SD formatting, or archive migration is authorized by this document.
