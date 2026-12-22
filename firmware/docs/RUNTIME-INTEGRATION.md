# Firmware Runtime Integration

## Current composition

The firmware entry point composes the following long-lived services:

- QuickActionQueue backed by the dedicated Preferences outbox adapter.
- QuickActionOutbox backed by the TLS WebSocket transport.
- Esp32QuickActionMetadataProvider, requiring a provisioned device ID and synchronized SNTP UTC.
- DeviceUiSession and QuickActionUiBridge.
- QuickActionRuntimeCoordinator, retaining a tapped action while trusted metadata is unavailable and rate-limiting retries.
- PersistentMessageStore backed by the two-slot LittleFS archive.
- IncomingMessageHandler and DeviceProtocolDispatcher, created only when a valid provisioned device ID is present.
- WebSocket event routing into the protocol dispatcher.

## Quick-action lifecycle

1. A calibrated UI session emits one typed quick action.
2. The coordinator requests a UUID, provisioned device ID, and trusted UTC timestamp.
3. If metadata is unavailable, the typed action remains in coordinator RAM and is retried; it is not silently discarded.
4. The bridge maps the typed action to the versioned Cloud catalog and commits it to the durable outbox.
5. The outbox sends the first queued frame only while the WebSocket is connected.
6. Dispatch attempts are separated by five seconds. A disconnect resets the retry gate so a reconnect can retry immediately.
7. A sent event remains in NVS until the protocol dispatcher validates the exact Cloud acceptance frame and matching event ID.
8. The queue removes the event only after that validated acceptance.

## Inbound Cloud lifecycle

- WebSocket text frames are bounded to 8 KiB before dispatch.
- The dispatcher validates protocol version, frame shape, device identity, UUIDs, and timestamps.
- Incoming messages are persisted idempotently to the local archive before the ack frame is sent.
- Configuration commands are passed to the versioned configuration manager and receive an applied/rejected ACK only after its storage operation.
- Invalid or untrusted frames do not mutate the outbox or archive.

## Explicitly not enabled yet

The transport is deliberately fail-closed. The current firmware does not start Wi-Fi or open a Cloud socket because a complete secure provisioning path for Wi-Fi credentials, device token, endpoint, and trusted CA material has not yet been implemented.

Do not solve this by hardcoding credentials, committing secrets, printing secrets over Serial, or storing them in unencrypted NVS. A secure provisioning design must define credential-at-rest protection and recovery before network activation.

The integrated `Esp32CydDisplaySurface` now initializes the candidate ILI9341/XPT2046 stack from `main.cpp`, renders the landscape UI, and exposes raw touch samples. Four-point calibration is required when no valid CRC-protected NVS calibration record exists; the calibration wizard uses a stable 40 ms press edge. The onboard active-low RGB indicator is also driven by the lighting controller. This is code integration only: the panel controller/pin map, backlight behavior, touch pressure threshold, calibration accuracy, shared-SPI behavior, and RGB PWM still require physical verification. Do not upload the display-enabled firmware until the final release phase and board wiring confirmation.

## Verification boundary

- Native tests verify the orchestration, queue durability semantics, metadata failure handling, retry throttling, and ACK retention.
- PlatformIO CI verifies compilation for the generic ESP32 target and the isolated CYD adapter; it does not prove that the adapter's candidate wiring matches the physical board.
- Neither CI nor compilation proves Wi-Fi, TLS, display, touch, SD, OTA, or Cloud end-to-end behavior on the physical board.
- Flashing firmware, deploying Cloud resources, enabling flash encryption/eFuse settings, and erasing/repartitioning storage require explicit owner approval and a separate hardware safety procedure.