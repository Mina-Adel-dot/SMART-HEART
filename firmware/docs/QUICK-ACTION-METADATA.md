# ESP32 Quick Action Event Metadata

The firmware must never invent a device identity or timestamp for an outbound
quick action. `Esp32QuickActionMetadataProvider` follows these rules:

- Reads the provisioned, non-secret device ID from NVS namespace
  `sh_identity`, key `device_id`.
- Generates an RFC 4122 version 4 event UUID using the ESP32 hardware random
  source.
- Uses UTC from the system clock only after the clock is plausibly synchronized
  (epoch must be at least 2026-01-01T00:00:00Z).
- Validates the complete event against protocol-v1 rules before returning it.
- Returns failure without modifying the caller's event if identity, time, UUID,
  or protocol validation is unavailable.

## Provisioning boundary

The provider does not provision credentials and does not connect Wi-Fi. A
separate authenticated onboarding/provisioning flow must write the assigned
device ID to the NVS key above and establish trusted UTC time before this
provider can create events. Do not hardcode a device ID, device token, Wi-Fi
password, or CA certificate in firmware source.

## Current integration status

This provider is a firmware building block. The current `main.cpp` does not
yet own a physical touch/display adapter or a complete Wi-Fi provisioning
flow, so it is not represented as an end-to-end active device path. No firmware
flash or cloud deployment is performed by this change.
