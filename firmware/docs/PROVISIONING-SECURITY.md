# Device Provisioning and Credential-at-Rest Gate

## Verified build baseline (2026-12-22)

The successful mainline ESP32 PlatformIO CI build resolved:

- PlatformIO Core: 6.1.18
- Espressif32 platform: 9.0.0
- Arduino-ESP32 framework package: 4.0.0
- Arduino-ESP32 4.0.0 is based on ESP-IDF 6.1.1, per the Espressif release notes.
- Target: generic `esp32dev`, 4 MB flash; this is a compile target, not a verified board definition.

The PlatformIO project previously left `platform = espressif32` floating. The project now pins the verified platform release to `espressif32@9.0.0` so subsequent CI builds do not silently move to a different platform/framework release. PlatformIO recommends pinning a specific platform version for reproducible builds.

This does not pin or configure a production partition table, enable NVS encryption, or change any device eFuse.

## Why network activation is currently disabled

The Cloud device endpoint requires four runtime values: Wi-Fi credentials, device ID, the one-time-issued device bearer credential, and a trusted Cloud CA certificate. The WebSocket transport already enforces TLS certificate validation and Bearer authentication, but the firmware has no approved secure provisioning source for these values.

Writing the device token or Wi-Fi password into source code, PlatformIO build flags, Serial logs, or ordinary unencrypted Preferences NVS would expose long-lived secrets. This repository intentionally does none of those things.

## Exact ESP32 storage-security constraint

The fitted controller is an original ESP32 (ESP32-D0WD-V3, revision 3.1), not an ESP32-S2/S3/C-series part. In the ESP-IDF 6.1.1 target headers for `components/soc/esp32/include/soc/soc_caps.h`, the classic ESP32 does not expose `SOC_HMAC_SUPPORTED`. Therefore the newer HMAC-peripheral-based NVS key-protection route is not available for this chip.

For this board, the built-in ESP-IDF NVS encryption path requires Flash Encryption to protect the NVS encryption-key partition. The partition table must include a 4 KiB `data,nvs_keys` partition marked `encrypted`; the NVS data partition is then initialized with NVS encryption. This means a correct persistent credential store is inseparable from a reviewed 4 MB partition layout and the Flash Encryption device lifecycle. It is not safe to add an NVS API call alone.

Important distinctions:

- ESP-IDF NVS encryption uses XTS-AES for confidentiality. It is not an AEAD record format and must not be described as cryptographic record authentication.
- NVS CRC/readback can detect accidental corruption and incomplete writes; it does not provide a cryptographic MAC against a capable physical attacker.
- Flash Encryption and Secure Boot are separate controls. Production firmware authenticity and rollback policy must be designed alongside the credential store.
- Flash Encryption changes eFuse state and restricts later flashing/recovery. The first-boot encryption pass must not be interrupted.

References:
- ESP-IDF 6.1 NVS Encryption: https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/api-reference/storage/nvs_encryption.html
- ESP-IDF 6.1 Flash Encryption: https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/security/flash-encryption.html
- ESP-IDF 6.1.1 ESP32 SoC capabilities: https://raw.githubusercontent.com/espressif/esp-idf/v6.1.1/components/soc/esp32/include/soc/soc_caps.h
- ESP-IDF 5.2 storage migration note on HMAC peripheral availability: https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/migration-guides/release-5.x/5.2/storage.html

## Required security properties

- The device credential must be stored as a secret and never logged or returned after provisioning.
- Wi-Fi credentials must survive reboot without being exposed in plaintext flash.
- The Cloud host and CA trust anchor must be integrity-protected; no insecure TLS fallback is allowed.
- Credential rotation must replace the stored credential and close the old authenticated socket.
- Provisioning failure must leave networking disabled rather than silently using defaults.
- Factory reset and credential recovery must be explicit, documented operations that do not erase the message archive unintentionally.

## Candidate implementation paths

1. **ESP-IDF NVS encryption plus Flash Encryption and Secure Boot.** This can protect NVS credentials at rest, but key provisioning and eFuse configuration are device-lifecycle operations. Enabling them can be irreversible and can affect recovery and future flashing. Do not run these operations without an owner-approved, board-specific procedure and recovery image.
2. **External secure element.** This offers a separate protected key store but requires additional hardware, cost, wiring, and integration; it conflicts with the current zero-cost constraint unless hardware is already available.
3. **Volatile-only provisioning.** Credentials can be injected into RAM for a one-session bench test, but the device cannot reconnect after reboot. This is not a production provisioning solution and must not be mistaken for persistent pairing.

## Release gate

Do not call WiFi.begin or Esp32WebSocketTransport.begin until a concrete credential provider passes tests for protected provisioning, encrypted-at-rest storage, corruption handling, rotation, and reset/recovery. Do not enable eFuse security settings, erase flash, or flash a provisioning build without explicit owner approval.

## Existing safeguards

- DeviceConnectionConfig validates the HTTPS host, fixed TLS port, device ID, 64-character lowercase hex token, and certificate PEM markers.
- Esp32WebSocketTransport uses beginSslWithCA, Bearer authorization, bounded text frames, heartbeat, and reconnect behavior.
- DeviceProtocolDispatcher accepts quick-action queue deletion only after a strictly validated Cloud acceptance frame with a matching event ID.