# Sprint 02 — Firmware Quick-Action Outbound Queue

**Goal:** Make device-originated quick actions retry-safe before connecting the physical touchscreen and Cloud WebSocket client.

## Implemented

- [x] Add a platform-independent `QuickActionEvent` model aligned with protocol v1.
- [x] Add a bounded queue (maximum 20 pending events by default).
- [x] Persist queue state through the existing atomic `IArchiveStorage` abstraction.
- [x] Keep one stable `eventId` for each queued event so reconnect retries are idempotent.
- [x] Remove an event only after the Cloud acceptance acknowledgement is processed by the caller.
- [x] Preserve the in-memory queue when a storage write fails.
- [x] Reject invalid UUIDs, device IDs, quick-action IDs, catalog versions, and timestamps.
- [x] Add a versioned binary format with CRC32 integrity checking.
- [x] Encode the queued event into the exact protocol-v1 `device.quick_action` JSON frame using only validated fixed fields.
- [x] Add native tests for reload persistence, deduplication, capacity, acknowledgement, failed writes, and corrupt storage.
- [x] Validate the queue, frame serializer, and native tests with GitHub Actions [Firmware Core Validation run #77](https://github.com/Mina-Adel-dot/SMART-HEART/actions/runs/50543737117).

## Still required

1. Implement the real SD/LittleFS storage adapter using the verified board wiring and the chosen archive path.
2. Add device UUID generation and ISO-8601 timestamp provider.
3. Connect the queue to an authenticated WebSocket client.
4. Serialize the queue head to the exact `device.quick_action` protocol frame.
5. Call `acknowledge(eventId)` only after receiving a matching `device.quick_action.accepted` frame.
6. Keep reconnect/backoff bounded and avoid blocking the display loop.
7. Add touchscreen quick-action selection and confirmation UI.
8. Run an end-to-end simulator test and then a physical board test.

## Important boundary

The queue is a native-tested core component only. It is not yet wired into `main.cpp`, SD card hardware, LittleFS, Wi-Fi, or WebSocket transport. No firmware was flashed to the physical ESP32.
