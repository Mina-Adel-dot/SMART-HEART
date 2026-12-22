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

The device connection record contains Wi-Fi SSID/passphrase, Cloud hostname and TLS port, device ID, the one-time-issued device bearer credential, and the trusted Cloud CA bundle. The WebSocket transport already enforces TLS certificate validation and Bearer authentication, but the firmware has no approved secure provisioning source for these values.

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

## 4 MB partition-layout candidate (not activated)

The last retrievable successful build artifact is from commit `c8bc31a29a5b43ec89b48ff9264e007645af51ce`. Its firmware image was 757,280 bytes and its compiled default partition table was:

| Label | Offset | Size |
|---|---:|---:|
| nvs | 0x9000 | 0x5000 |
| otadata | 0xE000 | 0x2000 |
| app0 | 0x10000 | 0x140000 |
| app1 | 0x150000 | 0x140000 |
| spiffs | 0x290000 | 0x160000 |
| coredump | 0x3F0000 | 0x10000 |

That artifact predates the latest provisioning changes and is not a current release image. The image size is only a baseline for capacity planning.

A candidate 4 MB layout that reserves the required encrypted NVS key partition while preserving two OTA slots is:

| Label | Type / subtype | Offset | Size | Flags |
|---|---|---:|---:|---|
| nvs | data / nvs | 0x9000 | 0x7000 | — |
| otadata | data / ota | 0x10000 | 0x2000 | — |
| nvs_keys | data / nvs_keys | 0x12000 | 0x1000 | encrypted |
| app0 | app / ota_0 | 0x20000 | 0x140000 | — |
| app1 | app / ota_1 | 0x160000 | 0x140000 | — |
| spiffs | data / spiffs | 0x2A0000 | 0x150000 | — |
| coredump | data / coredump | 0x3F0000 | 0x10000 | — |

This layout is arithmetically within 4 MiB and preserves the current app-slot size, but it is only a planning candidate. It has not been built, tested with the actual LittleFS adapter, checked against the final OTA implementation, or flashed. The prior 757,280-byte image would leave about 540 KiB in each 1.25 MiB app slot; the current firmware may be larger. Before adoption, CI must build against this table, enforce an app-size budget, verify LittleFS label/format behavior, test OTA slot switching/rollback, and confirm that all required data survives upgrade and recovery.

Do not set `board_build.partitions` to this candidate or flash it until the owner approves the full Flash Encryption / Secure Boot / OTA / recovery procedure. Partition-table changes can make existing flash contents inaccessible and may require migration or backup.

## Required security properties

- The device bearer credential and Wi-Fi passphrase must be stored as secrets and never logged or returned after provisioning.
- Wi-Fi SSID is limited to 1–32 bytes; the supported passphrase format is 8–63 printable ASCII bytes or a 64-character hexadecimal PSK.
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

- DeviceConnectionConfig validates Wi-Fi SSID/passphrase bounds, the HTTPS host, fixed TLS port, device ID, 64-character lowercase hex token, and certificate PEM envelope/base64 structure.
- Esp32WebSocketTransport uses beginSslWithCA, Bearer authorization, bounded text frames, heartbeat, and reconnect behavior.
- DeviceProtocolDispatcher accepts quick-action queue deletion only after a strictly validated Cloud acceptance frame with a matching event ID.