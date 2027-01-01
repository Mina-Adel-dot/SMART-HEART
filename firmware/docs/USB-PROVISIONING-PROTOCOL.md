# USB Provisioning Protocol — Proposed Security Design

**Status:** Design proposal only; not implemented or approved for device use.

## 1. Scope and non-goals

This document defines a candidate authenticated, confidential USB-serial provisioning channel for the classic ESP32 target. It does not authorize Flash Encryption, Secure Boot, eFuse changes, partition-table changes, credential persistence, or production pairing.

The current `SHPR` frame codec uses CRC32. CRC32 detects accidental corruption; it does not authenticate a peer, encrypt data, or prevent replay. It must never be treated as a secure provisioning channel.

## 2. Hardware and operator flow

- The device remains touch-first; no on-device keyboard or free-text entry is required.
- The owner opens a dedicated **USB Setup** screen using the touchscreen.
- The device generates a cryptographically random 128-bit one-time pairing code and displays it as 32 hexadecimal characters.
- A local host CLI opens the selected serial port and prompts the owner to enter that code locally. The code must never be pasted into ChatGPT, a ticket, source code, build flags, or logs.
- The code expires after 60 seconds, is accepted for one session only, and is cleared from RAM on success, failure, timeout, or screen exit.
- The device must not display or accept provisioning while its secure random source is unavailable.

A 128-bit code is deliberately longer than a human PIN. It is a high-entropy, one-time secret, not a reusable password. Anyone who can observe or obtain it during the pairing window may be able to join that session.

## 3. Cryptographic session proposal

Use primitives already expected to be available in the ESP32 mbedTLS build, subject to compile-time API verification against the pinned Arduino-ESP32 / ESP-IDF toolchain:

- Ephemeral ECDH over NIST P-256 for forward secrecy.
- HKDF-SHA-256 for key derivation.
- HMAC-SHA-256 for explicit mutual transcript authentication.
- AES-256-GCM for authenticated encryption of all post-handshake messages.

Candidate handshake:

1. Host sends protocol version, a fresh 128-bit host nonce, and an ephemeral P-256 public key.
2. Device checks the pairing window, generates a fresh 128-bit device nonce and ephemeral P-256 key pair, then returns its nonce and public key.
3. Both sides derive the ECDH shared secret. HKDF input material must combine the shared secret with the one-time pairing code; the salt binds both nonces, and the info string includes a fixed protocol/domain identifier and version.
4. Derive independent keys for host proof, device proof, host-to-device AEAD, and device-to-host AEAD. Never reuse one key for multiple directions or purposes.
5. Each side verifies an HMAC over the complete, canonical handshake transcript. No configuration payload is accepted until both proofs succeed.
6. All subsequent messages use AES-GCM. Associated data binds protocol version, message type, session identifier, direction, and sequence number. Each direction has an independent monotonic sequence space; duplicate, out-of-order, or reused nonces are rejected.
7. The device accepts one bounded configuration message, validates every field, and returns an encrypted result. The host must verify the encrypted response before reporting success.

The implementation must use reviewed, tested mbedTLS APIs and fixed test vectors. Do not invent cryptographic primitives or roll custom curve, KDF, MAC, or AEAD code.

## 4. Framing and parser requirements

- Use a bounded binary serial framing layer with explicit version, message type, payload length, and session sequence.
- Select and test a robust delimiter/escaping strategy (for example COBS) so a dropped byte can be resynchronized without treating arbitrary serial data as a valid message.
- Enforce a strict maximum frame size before allocating or copying payloads.
- Reject unknown versions, message types, duplicate fields, truncated frames, oversized frames, invalid lengths, replayed sequence numbers, and invalid AEAD tags.
- Clear partially received sensitive buffers on every abort path.
- CRC may be retained for early accidental-corruption detection, but AEAD authentication is mandatory and authoritative.

The existing SHPR codec must not carry real credentials until this authenticated-encryption layer is implemented and reviewed.

## 5. Provisioning and storage gates

A successful USB session is not sufficient to persist credentials.

The device may call `provisionDeviceConnection` only after:
- the transport implementation has completed mutual authentication and AEAD verification;
- the security lifecycle verifier has independently confirmed the approved device lifecycle;
- the configuration passes `DeviceConnectionConfig::isValid()`; and
- the concrete store reports `ProtectedReady` only after an atomic protected write and successful protected readback.

The current repository does not yet satisfy these conditions:
- no USB-serial provisioning transport or handshake is wired into `main.cpp`;
- the current channel-security enum is a coordinator gate, not proof by itself;
- the ordinary `esp32dev` PlatformIO configuration does not enable NVS encryption;
- the protected NVS adapter intentionally fails closed unless the required Flash Encryption release state and `nvs_keys` partition are present;
- no approved partition/eFuse/recovery lifecycle has been activated.

Therefore, this proposal does not make persistent device provisioning available.

## 6. Required tests before integration

### Host/device protocol tests
- Shared handshake test vectors produce identical session keys on host and device.
- Incorrect pairing code fails mutual authentication.
- Modified handshake transcript, public key, nonce, or proof is rejected.
- Modified ciphertext or associated data fails AEAD authentication.
- Replayed, duplicated, skipped, or direction-confused sequence numbers are rejected.
- Session expiry, repeated attempts, disconnects, serial noise, and partial frames fail closed.
- Parser fuzzing and maximum-size boundary tests pass.
- No test logs pairing codes, plaintext credentials, derived keys, or decrypted configuration.

### Provisioning/store tests
- No storage read or write occurs before channel authentication and lifecycle verification.
- No Wi-Fi or WebSocket startup occurs after any failure.
- Storage write, readback, corruption, rotation, power-loss, and reset/recovery cases are tested.
- Existing message archive and SD-card data remain untouched by credential reset/recovery.

### Release checks
- Native tests pass with warnings treated as errors.
- ESP32 target compiles with the exact pinned toolchain.
- Firmware size and heap/stack use are measured; cryptographic operations must not starve display, touch, or archive tasks.
- A hardware bench test verifies serial reconnect, pairing expiry, and recovery without enabling irreversible security eFuses.

## 7. Security limitations

- A compromised host can read credentials after the owner enters the pairing code and before they are encrypted by the CLI. The host must be treated as trusted.
- Physical observation of the one-time code during its validity window can compromise the pairing session.
- USB channel security does not protect secrets at rest. Flash/NVS encryption, Secure Boot, OTA rollback policy, and recovery remain separate release gates.
- A 128-bit one-time code plus ephemeral ECDH is not a substitute for secure boot or physical tamper resistance.
- The design must be reviewed before implementation is labeled production-ready.

## 8. Explicitly prohibited actions without owner approval

Do not:
- burn or change eFuses;
- enable Flash Encryption or Secure Boot;
- activate a new partition table or erase flash;
- format, migrate, or clear the SD card or message archive;
- write real Wi-Fi passwords or device tokens to ordinary Preferences/NVS;
- claim that USB attachment, CRC32, or a caller-supplied enum proves authentication.
