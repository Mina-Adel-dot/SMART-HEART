# SMART HEART — Secure Device Provisioning Design

**Status:** Engineering design / implementation gate; not a claim of implemented secure storage.  
**Scope:** ESP32-2432S024R (HW-950), Wi-Fi credentials, per-device bearer token, Cloud endpoint, and TLS trust anchor.  
**Release posture:** Network startup remains disabled until every gate in this document is implemented and verified.

## 1. Why this is a release blocker

The firmware currently has a runtime-only `DeviceConnectionConfig` and a CA-verifying WSS adapter, but no protected persistent credential provider. The existing `sh_identity/device_id` Preferences value is an identifier, not a secret. Ordinary Preferences/NVS storage must not be used for Wi-Fi passwords or the device bearer token.

The application must fail closed when credentials are absent, malformed, partially written, revoked, or unreadable. It must never fall back to hardcoded credentials, insecure TLS, plaintext NVS, or a public provisioning endpoint.

## 2. Security objectives and threat boundary

Protect against:
- Accidental credential disclosure through Git, build artifacts, Serial logs, crash output, or support bundles.
- Reading Wi-Fi credentials and the device bearer token from a removed flash chip or ordinary flash dump.
- Partial provisioning writes that leave a mixed or unusable configuration.
- Reuse of a revoked/rotated token.
- Downgrade to non-TLS or certificate-unverified transport.
- Stale or tampered endpoint / device identity configuration.

Not fully solved by encrypted NVS alone:
- A compromised/running firmware image may read credentials in RAM.
- A physically invasive attacker with board access may use debug/boot interfaces unless lifecycle controls are applied.
- TLS CA validation does not itself authenticate the owner; the device token remains the device identity credential.
- A Privacy PIN is not cryptographic storage protection.

## 3. Proposed target architecture (subject to hardware sign-off)

### 3.1 Protected storage

Use ESP-IDF NVS encryption with a dedicated NVS partition for connection secrets, and enable the ESP32 Flash Encryption lifecycle required to protect the NVS encryption-key material at rest. For the fitted original ESP32, the HMAC-peripheral NVS key-protection route is unavailable; the built-in route requires the encrypted `nvs_keys` partition. NVS encryption uses XTS-AES for confidentiality, not AEAD. Store the following as one versioned, CRC-checked record (CRC detects accidental corruption; it is not a cryptographic MAC):
- Wi-Fi SSID (1–32 bytes) and WPA2/WPA3 passphrase (8–63 printable ASCII bytes or a 64-character hexadecimal PSK).
- Cloud host and fixed TLS port.
- Device ID.
- Per-device bearer token.
- Root CA PEM / trust-anchor bundle (maximum 4096 bytes) and trust-bundle version.
- Record schema version and monotonically increasing provisioning generation.

Do not place secrets in the existing ordinary Preferences namespaces. Keep non-secret UI settings and calibration data separate from connection secrets. Do not assume that merely placing a blob in NVS encrypts it.

**Important irreversible gate:** Flash encryption / Secure Boot configuration may burn eFuses and change device lifecycle behavior. No eFuse programming, flash encryption activation, Secure Boot activation, partition-table migration, or destructive flash operation is authorized by this design document. These require a separately reviewed, board-specific provisioning procedure and the owner's explicit approval after backup/recovery implications are explained.

Before implementation, verify the exact ESP32 silicon revision, supported security features, PlatformIO/Arduino-ESP32 toolchain support, partition layout, OTA compatibility, recovery strategy, and whether the chosen NVS-encryption mode is compatible with the final OTA design. Do not assume generic ESP32 documentation proves this exact board configuration.

### 3.2 Provisioning channel

Preferred first-release provisioning candidate: physically attached USB-serial setup performed by a host-side tool while the device is in a deliberately entered provisioning mode.

Requirements:
- Require physical presence and an explicit device-side setup gesture / controlled boot mode.
- Use a bounded, versioned request/response protocol with length limits and integrity checks.
- Never echo secret fields, write them to Serial logs, or include them in error strings.
- Validate all fields before commit; reject unknown fields and unsupported schema versions.
- Commit to the protected store using a recoverable two-phase record (staged write, read-back verification, then active-generation switch).
- Keep network startup disabled until read-back validation succeeds.
- Exit provisioning mode automatically after success or a bounded timeout; require physical re-entry for another provisioning session.
- Do not create an unauthenticated Wi-Fi AP, captive portal, or unauthenticated network provisioning endpoint.
- Host tool must not persist secrets in shell history, logs, temporary files, telemetry, or source control.

USB serial is a candidate transport, not a complete physical security boundary. The final lifecycle procedure must document physical-access assumptions and how debug interfaces are restricted.

### 3.3 Runtime gate

Network manager startup must require all of the following:
1. Protected storage reports `ProtectedReady` only after the approved encryption/lifecycle policy is verified.
2. Wi-Fi SSID and password satisfy the supported bounds/format; record schema and generation are valid.
3. Wi-Fi SSID/password and device token are present and pass strict bounds/format checks.
4. Device ID is valid and matches the provisioned Cloud device record.
5. Host is a valid DNS hostname, port is the approved TLS port, and the trust bundle is structurally valid.
6. TLS backend performs certificate-chain and peer verification; no insecure fallback exists.
7. Configuration has not been locally marked as revoked / recovery-required.

If any condition fails, keep Wi-Fi and WSS disabled, retain local UI/storage functionality, and expose only a non-sensitive diagnostic status code.

### 3.4 Rotation, reset, and recovery

- Rotate/revoke the device token through the owner-authenticated Cloud workflow; provision the replacement through the same physical channel.
- Do not erase the old protected record until the new record has been committed and read back successfully.
- A failed replacement must leave the previous record intact, but Cloud revocation may make that previous token unusable; report this state clearly.
- Factory reset must distinguish user data from device credentials. No automatic credential wipe or flash erase is allowed.
- Recovery must not silently downgrade to plaintext storage or accept an unknown CA.
- Maintain a documented owner-controlled recovery path if the protected NVS partition is corrupt or the encryption key material is unavailable.

## 4. Required firmware interfaces

Implement behind testable interfaces rather than coupling application code to Preferences:
- `IProtectedDeviceConnectionStore::save(record)` — atomic generation commit; never returns `ProtectedReady` before commit completes.
- `IProtectedDeviceConnectionStore::load(record)` — returns `ProtectedReady` only when the selected record is readable and its format/integrity checks pass.
- An explicit reset/recovery operation must be implemented separately and must never run automatically.
- `ProvisioningProtocol::handle(request)`
- `ConnectionReadiness::evaluate(record, storageStatus, lifecycleStatus)`

Production ESP32 implementation must use the approved encrypted NVS partition and must fail closed if encryption/lifecycle state is not confirmed. `ProtectedReady` is a policy state, not a claim that XTS-AES NVS records are cryptographically authenticated. Native tests should use a fake protected store only; a fake store must never be linked into the production firmware target.

## 4.1 Bounded provisioning frame codec

The platform-independent codec now defines a version-1 binary request envelope:

| Offset | Size | Meaning |
|---:|---:|---|
| 0 | 4 | ASCII magic `SHPR` |
| 4 | 1 | Protocol version (`1`) |
| 5 | 1 | Message type (`1`, provision record) |
| 6 | 2 | Payload length, unsigned big-endian |
| 8 | variable | Tagged fields |
| end-4 | 4 | CRC32, big-endian, over header and payload |

Each tagged field is `tag:u8, length:u16-be, value:length bytes`. Required tags are schema version, Wi-Fi SSID, Wi-Fi password, host, TLS port, device ID, device bearer token and root CA PEM. Duplicate, unknown, missing, truncated, oversized and unsupported fields are rejected. Decode is transactional: the caller's output configuration is changed only after the entire frame and resulting configuration pass validation.

The frame ceiling is 8192 bytes; the root CA bundle ceiling is 4096 bytes. CRC32 detects accidental transmission corruption only. It does not authenticate the host, protect against malicious modification, or encrypt the payload. The transport must only accept frames while the user deliberately enters a physically present provisioning mode. The codec is not yet connected to USB serial, and no persistent store is invoked by decoding a frame.

## 5. Acceptance test matrix

| Area | Required cases | Pass condition |
|---|---|---|
| Missing/corrupt store | no record, bad CRC, corrupt ciphertext, wrong schema, truncated record | Wi-Fi/WSS remain disabled; no secret output |
| Validation | invalid host, wrong port, malformed token, empty SSID, oversized fields, malformed CA | request rejected before commit |
| Atomic provisioning | power loss before stage, during stage, before activation, after activation | previous active generation remains recoverable or new complete generation is active; never mixed fields |
| Confidentiality | inspect Serial logs, crash logs, build artifacts, ordinary NVS namespace | no Wi-Fi password or bearer token appears |
| Storage protection | read raw flash / encrypted partition in the approved lab procedure | secrets are not recoverable as plaintext |
| TLS | untrusted CA, expired cert, wrong hostname, missing trust anchor, handshake failure | connection rejected; no insecure fallback |
| Identity | wrong device ID/token, revoked token, rotated token | old/revoked credential rejected by Cloud |
| Runtime | Wi-Fi unavailable, DNS failure, reconnect, clock unavailable | bounded retry; local UI remains usable; no credential loss |
| OTA compatibility | interrupted update, rollback, NVS schema migration | credential store survives supported update/rollback without downgrade |
| Recovery | corrupted protected partition, unavailable key material | explicit recovery state; no auto-format or plaintext fallback |

## 6. Implementation order

1. Record exact silicon/toolchain/partition facts and produce a non-destructive security capability report.
2. Add platform-independent record schema, validation, readiness policy, and exhaustive native tests.
3. Add a production-only encrypted-NVS adapter behind the protected-store interface; keep it disabled until lifecycle status can be proven.
4. Add host-side USB-serial provisioning tool and protocol tests; redact all secret-bearing values.
5. Add recoverable two-generation commit and corruption/power-cut tests.
6. Add hardware lifecycle provisioning runbook and recovery image strategy.
7. Obtain explicit owner approval before any eFuse / flash-encryption / Secure Boot / partition operation.
8. Only after the protected store is verified, wire Wi-Fi startup, TLS WSS, reconnect, heartbeat, sync, replay, and end-to-end message tests.
9. Verify token rotation/revocation and OTA compatibility before release.

## 7. Current decision

**Do not enable Wi-Fi or WebSocket startup yet.** The repository currently has no approved protected-at-rest credential path. The existing runtime-only TLS adapter is not sufficient to make networking safe. The existing device ID in ordinary Preferences is not a secret and must not be treated as proof of secure provisioning.

This document is an engineering design and acceptance contract only. It does not provision the device, encrypt flash, program eFuses, deploy Cloud resources, or certify production security.
