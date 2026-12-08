# SMART HEART Protocol

This directory contains the versioned contract shared by the web app, cloud service, ESP32 firmware, and simulator.

## Rules
- Protocol version starts at 1; breaking changes require a new major protocol version.
- JSON payloads are UTF-8 and include schemaVersion.
- Events use a unique eventId, deviceId, and UTC createdAt timestamp unless a schema explicitly defines a device-independent command.
- State-changing commands must be idempotent or carry a stable command identifier.
- The device acknowledges accepted commands; the cloud tolerates retries and duplicate delivery.
- Media binaries travel over authenticated HTTPS using short-lived, scoped URLs. Only metadata and transfer commands use the control channel.
- Never put credentials, access tokens, or private URLs in logs.

## Initial event families
- Message: durable user-authored text delivered to the device.
- Mood: current emotional/visual preset.
- Pulse: heart-light animation parameters.
- Device status: heartbeat, connectivity, firmware/protocol versions, and capabilities.
- Media manifest: metadata and bounded download instructions for media stored on device.

JSON Schema files in schemas/ are the machine-readable source of truth. Transport topics and acknowledgement semantics will be documented in events.md.
