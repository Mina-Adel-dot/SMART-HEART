# SMART HEART — Secure Provisioning Gap Analysis and Implementation Plan

**Checkpoint:** 2027-01-02  
**Target:** ESP32-2432S024R / HW-950, ESP32-D0WD-V3 revision 3.1, 4 MB flash  
**Status:** Design review only. No provisioning endpoint, credential write, partition change, eFuse operation, or firmware upload is authorized by this document.

## Executive decision

The repository contains useful provisioning building blocks, but it does **not** yet contain an end-to-end provisioning implementation. Keep Wi-Fi and WebSocket startup fail-closed.

Current pieces:
- Temporary WPA2 SoftAP with a random 16-character passphrase and a static captive-portal page.
- Hardware-independent DeviceClaimProvisioningFlow state machine.
- Bounded binary provisioning frame codec.
- provisionDeviceConnection coordinator that validates channel/lifecycle status, saves through IProtectedDeviceConnectionStore, and verifies readback.
- ESP32 NVS adapter that reports readiness only when NVS encryption, Flash Encryption release-mode checks, and an NVS key partition are present.

These pieces are not connected into a working phone flow. The SoftAP portal currently exposes only / and /api/status; the latter explicitly returns setupAvailable:false. There is no form/API endpoint, no HTTP-to-claim adapter, and no concrete IAuthenticatedDeviceClaimClient implementation connected to the state machine.

## Verified implementation gaps

### 1. Phone portal is a placeholder

firmware/src/esp32_mobile_setup_portal.cpp:
- Creates a WPA2 access point with one client slot and a per-session random passphrase.
- Serves a static welcome page.
- Exposes only /api/status, returning setupAvailable:false.
- Has no credential form, request-authentication token, claim request endpoint, poll endpoint, CSRF/origin defense, or connection to DeviceClaimProvisioningFlow.
- The runtime starts the portal when setup mode is selected. There is no explicit session expiry or automatic stop path in the current runtime.

Do not add a password form until requests are bound to a short-lived authenticated device setup session. Do not transmit credentials to an unauthenticated or unverified HTTP handler.

### 2. Claim orchestration is abstract, not connected

DeviceClaimProvisioningFlow defines the intended sequence: validate the local channel and lifecycle; send a setup code to an authenticated HTTPS claim client; retain Wi-Fi credentials temporarily while owner approval is pending; poll with a short-lived token; validate the completed response; persist through the protected store; verify readback; clear temporary secrets.

However, authenticatedAndConfidential() is an adapter assertion, not proof by itself. The concrete adapter must demonstrate CA and hostname validation, no insecure TLS fallback, bounded response parsing, and secret redaction. The local adapter must bind the request to the live WPA2 session and a one-time, expiring setup challenge.

### 3. Startup currently collapses storage failures into setup mode

In firmware/src/main.cpp, every result other than ProtectedReady currently sets mobileSetupMode = true.

The storage adapter distinguishes NotProvisioned, IntegrityFailure, UnsupportedSchema, and IoFailure. These states must not be treated alike. Only a positively identified NotProvisioned device may enter first-time claim mode. Corrupt, unsupported, or unreadable protected storage must enter a visible recovery-required state and must not offer an automatic re-claim/reset path. Otherwise a future portal implementation could turn storage damage into unintended ownership takeover or credential replacement.

This classification must be fixed and covered by tests before connecting any credential-writing endpoint.

### 4. Credential-at-rest protection is not enabled on the default build

firmware/platformio.ini defines only the generic esp32dev environment. It does not select a secure partition table or configure NVS encryption. The ESP32-D0WD-V3 is classic ESP32; the existing security note identifies the NVS key partition plus Flash Encryption release-mode requirements for this target.

The NVS adapter CRC32 and readback are corruption checks, not cryptographic authentication. Confidentiality depends on ESP-IDF NVS encryption and the protected key partition being correctly configured. Do not describe CRC as a MAC or protection against physical attackers.

The existing candidate 4 MB partition layout is planning material only. It is not approved, built against the current application, or validated with LittleFS/OTA/recovery. The current OTA slot is 1,310,720 bytes and the latest verified firmware image leaves only 1,586 bytes of headroom. No partition or build-flag changes are proposed here.

## Required target architecture

### A. First-time setup state machine

```text
BOOT
  |
  +-- protected store = ProtectedReady + valid record
  |       -> load identity -> connect Wi-Fi -> trusted SNTP -> CA-pinned WSS
  |
  +-- protected store = NotProvisioned
  |       -> short-lived WPA2 setup AP -> phone setup session
  |       -> HTTPS claim request -> owner approval in dashboard
  |       -> poll claim -> validate response -> protected atomic save
  |       -> readback verification -> stop AP -> reboot/reload -> normal startup
  |
  +-- protected store = IntegrityFailure / UnsupportedSchema / IoFailure
          -> recovery-required screen + non-secret diagnostic code
          -> no claim AP, no credential overwrite, no automatic reset
```

### B. Local phone-to-device channel

- WPA2 AP password must be generated from ESP hardware RNG, shown only to the person physically operating the device, and never logged or exposed through status APIs.
- Add a one-time setup nonce/challenge with a short expiry and replay protection. Bind it to the current AP session and a single accepted setup request.
- The phone form must use POST only, strict field bounds, no third-party assets, no caching, no referrer, and no credentials in URLs.
- Treat HTTP over a WPA2 AP as a constrained local link, not as a globally authenticated identity channel. Require the setup challenge and owner approval before any cloud-issued device credential is accepted.
- Do not accept setup input from arbitrary clients after the one allowed station has authenticated.
- Rate-limit malformed attempts and setup-code guesses; expire and stop the AP on success, cancellation, timeout, or lifecycle failure.
- Never echo Wi-Fi passwords, setup codes, poll tokens, or device credentials in HTML, JSON, Serial logs, or errors.

### C. Cloud owner-approval channel

- Device-to-Cloud requests must use HTTPS with CA and hostname verification. Never use setInsecure(); never downgrade to HTTP.
- Claim requests use a high-entropy one-time setup code and short-lived request/poll tokens. Store only hashes of claim/poll secrets server-side where possible.
- The dashboard must show a clear device identity/comparison phrase and require explicit owner approval.
- Approval is bound to one device claim request and expires quickly. Rejected/expired requests must be terminal and non-replayable.
- The device credential is returned once, only after owner approval, and must never be returned by later status/list endpoints.
- Polling must be bounded and rate-limited. Responses must have strict content-type, size, schema, device ID, token length, and expiry checks.

### D. Protected persistence and rotation

- Do not write credentials until all channel, lifecycle, response, and configuration checks pass.
- Save through the protected NVS adapter only after board-specific encrypted-NVS prerequisites are verified.
- Preserve alternating-slot atomic commit and readback verification; never erase the previous valid slot before the new slot is committed and verified.
- Never return ProtectedReady from ordinary Preferences or an unencrypted NVS partition.
- Clear temporary Wi-Fi password, setup code, poll token, and device credential buffers on every success/failure/cancel/timeout path. Avoid unnecessary string copies.
- Credential rotation must commit the new record, read it back, then close the old authenticated WebSocket and reconnect using the new credential.
- Recovery/reset must be a deliberate physical-owner operation with a documented recovery image and archive-preservation procedure. Resetting network credentials must not format SD or erase messages/photos.

## Implementation sequence

1. **Pure-core tests:** distinguish every storage result; ensure only NotProvisioned can enter claim state; test replay, timeout, cancellation, owner rejection, malformed response, lifecycle change, readback failure, and secret clearing.
2. **Cloud claim contract:** document request/approval/poll schemas, token entropy/lifetime, one-time credential return, rate limits, idempotency, and audit events. Add Worker tests before device integration.
3. **Local portal adapter:** implement challenge-bound POST and polling UI, AP timeout, one-client enforcement, no-store headers, strict bounds, and redaction. Keep credential writes disabled until the claim flow is fully connected.
4. **Authenticated HTTPS adapter:** implement a concrete claim client using CA and hostname verification, bounded JSON parsing, and explicit TLS failure handling. Add native/fake-client and hardware-independent integration tests.
5. **Storage build profile:** prepare a separate candidate PlatformIO environment and partition table only after flash-size budget and recovery plan review. Build and inspect generated partition metadata; do not flash.
6. **Security review:** verify ESP32-D0WD-V3 capabilities, key generation/protection, first-boot encryption behavior, Secure Boot compatibility, OTA signing/rollback, UART download-mode implications, and physical recovery.
7. **Owner-approved hardware phase:** only after a written board-specific recovery plan and explicit approval, perform a staged bench procedure with a known-good recovery image and preserved flash backup. No irreversible eFuse action is implied by earlier steps.
8. **End-to-end acceptance:** verify provisioning, reboot persistence, Wi-Fi reconnect, trusted SNTP, CA-pinned WSS, credential rotation, owner/device messaging, media, and recovery on the actual board.

## Acceptance matrix

| Scenario | Required result |
|---|---|
| Blank protected store (NotProvisioned) | Setup AP can start with bounded session and one-time challenge |
| Valid protected record | No setup AP; normal protected network startup |
| Corrupt NVS record | Recovery-required; no re-claim or overwrite |
| Unsupported schema | Recovery-required; preserve data |
| NVS read/I/O failure | Fail closed; no claim AP |
| Wrong/expired setup challenge | Reject; rate-limit; do not retain submitted credentials |
| Cloud TLS/hostname failure | Abort; no fallback; no credential write |
| Owner rejects/expires claim | Clear temporary secrets; AP/session closes |
| Cloud response malformed/wrong device | Reject; no credential write |
| NVS save/readback failure | No ProtectedReady; retain previous valid slot |
| Reboot after successful provision | Load same protected record and reconnect |
| Credential rotation | New record verified before old socket is closed |
| Network reset | Does not erase SD archive or message/photo data |
| Serial/log inspection | No Wi-Fi password, setup code, poll token, or device credential |

## Explicit non-actions in this phase

- No board_build.partitions change.
- No NVS encryption enablement, Flash Encryption, Secure Boot, eFuse burn, or key-generation command.
- No flash erase, firmware upload, or device provisioning.
- No production Cloud deployment, D1 migration, or secret modification.
- No weakening of fail-closed behavior to make setup appear functional.

## Completion definition

Provisioning is complete only when the concrete phone portal, authenticated Cloud claim client, owner approval, protected persistence, lifecycle/recovery behavior, tests, and physical acceptance all work together on the exact ESP32-D0WD-V3 board. Interfaces and placeholder screens alone are not completion.