# ESP32 device credential storage — implementation boundary

**Target:** ESP32-2432S024R / HW-950, ESP32-D0WD-V3 revision 3.1  
**Status:** Encrypted-NVS adapter implemented; hardware security provisioning and runtime integration remain blocked.

## What the source now provides

`Esp32EncryptedNvsDeviceConnectionStore` implements `IProtectedDeviceConnectionStore` using two alternating, generation-numbered NVS records. Each record includes schema validation and CRC integrity checking. Writes are read back and verified before the store reports `ProtectedReady`.

The adapter is deliberately fail-closed. Before opening the credential namespace it requires:
- hardware Flash Encryption to already be enabled in verified release mode; and
- the firmware to be compiled with `CONFIG_NVS_ENCRYPTION` and the partition table to contain the `nvs_keys` data partition. The ESP-IDF default NVS initialization path then applies NVS encryption; the adapter checks the build-time gate and key-partition presence.

It never initializes Flash Encryption, generates NVS keys, burns or changes eFuses, erases a partition, changes the partition table, or formats storage. If either encryption check fails, load/save return `IoFailure` and credentials are not written.

## Why this is not yet release-ready

The current PlatformIO environment still uses the generic default partition layout. It does not yet declare the NVS key partition and NVS encryption build configuration required by the Flash-Encryption-based NVS scheme. The current runtime also does not yet wire this adapter into an authenticated provisioning/reset/recovery flow, and `SecurityLifecycleStatus::Verified` still has no production verifier.

Espressif documents that NVS encryption uses XTS-AES and, in the Flash-Encryption-based scheme, stores its NVS keys in a separate `nvs_keys` partition protected by Flash Encryption. The default partition tables do not include that key partition. See the [ESP-IDF NVS Encryption guide](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32/api-reference/storage/nvs_encryption.html) and [Flash Encryption guide](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32/security/flash-encryption.html).

## Required release procedure

1. Back up and verify the entire current flash before any partition migration. Preserve the microSD card and its photo archive.
2. Confirm the exact flash size and active partition table from the physical board; do not infer it from the firmware build.
3. Prepare a separately named secure PlatformIO environment and partition table containing the required NVS key partition. Keep the existing environment unchanged for recovery.
4. Enable the ESP-IDF NVS encryption configuration using the Flash-Encryption-based key-protection scheme. Do not enable the HMAC-based scheme on this board without verified SoC support.
5. Build and inspect bootloader, partition table, app size, OTA slots, NVS key partition, and recovery image before touching the device.
6. Create and protect unique per-device Flash Encryption and Secure Boot keys. Keep signing and encryption keys outside GitHub and outside the normal project directory.
7. Review the ESP32-D0WD-V3 eFuse plan and recovery constraints. Secure Boot v2 and Flash Encryption affect serial reflashing; production-mode changes are irreversible.
8. Only after a written board-specific recovery plan and explicit physical-device approval, provision the hardware and verify the eFuse state, encrypted NVS state, and readback behavior.
9. Implement and test the authenticated provisioning transport, reset/recovery, credential rotation, and network startup. Until then, keep Wi-Fi/WSS fail-closed.

## Security properties and limits

- The adapter protects credentials at rest only when both hardware Flash Encryption is active in verified release mode and NVS encryption is already active.
- CRC32 is an integrity/error-detection check for the record format, not a cryptographic authenticator.
- The adapter does not provide provisioning-channel confidentiality, owner authorization, Secure Boot verification, anti-rollback, or physical tamper resistance.
- Do not mark `SecurityLifecycleStatus::Verified` merely because the adapter can read a credential record.
- Do not run `esp_flash_encrypt_enable()`, `esp_flash_encrypt_init()`, `esp_flash_encryption_set_release_mode()`, `espefuse burn`, or erase/partition commands automatically from firmware or CI.
