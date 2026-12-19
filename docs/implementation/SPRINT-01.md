# Sprint 01 — Cloud-originated Device Messages

**Goal:** Complete the missing device-to-owner message direction on top of the existing Cloud Worker message/acknowledgement foundation.

## Existing evidence inspected

- `cloud/worker/src/index.ts` routes authenticated WebSocket roles `device` and `web` and exposes an authenticated messages endpoint.
- `cloud/worker/src/device-room.ts` stores owner-created messages, delivers `command.message` frames to devices, and processes device acknowledgements that are relayed to web clients.
- The current `webSocketMessage` implementation accepts only `ack` frames from the device. It does not yet implement a persisted device-originated message/quick-action event.
- `firmware/src/main.cpp` is currently a serial lighting preview, not a live touchscreen/network application.

## Implementation status — 2026-12-19

**Cloud Worker implementation:** Implemented on `codex/connected-memory-implementation`.

- [x] Protocol-v1 `device.quick_action` frame and server-owned catalog v1.
- [x] Reject malformed payloads, unknown action IDs, unsupported catalog versions, and event-ID collisions.
- [x] Persist device-originated messages in the Durable Object message history.
- [x] Deduplicate retries using the device ID and stable event ID; replay returns the original message ID.
- [x] Notify connected owner-role clients with `device.message.created`.
- [x] Reuse authenticated message history for dashboard reconnect/reload.
- [x] Add WebSocket integration tests for live delivery, persistence, retry deduplication, invalid catalog entries, and event-ID collision.
- [x] Document the v1 frame and fixed action catalog in `docs/protocol/DEVICE-QUICK-ACTIONS-V1.md`.
- [x] Extend the mock device to send a stable quick-action event when `QUICK_ACTION_ID` is configured, and retry after reconnect until Cloud acceptance.

**Validation:** GitHub Actions run [#15](https://github.com/Mina-Adel-dot/SMART-HEART/actions/runs/50543439137) passed typecheck, all 22 Worker tests, and simulator syntax validation, including the event-ID collision regression test. The simulator quick-action option was added afterward and is being validated in [run #16](https://github.com/Mina-Adel-dot/SMART-HEART/actions/runs/50543473601).

**Not implemented yet:** firmware outbound queue, local durable retry storage, touchscreen quick-action UI, live dashboard UI rendering, and deployed end-to-end hardware verification. No firmware has been flashed.

## Implementation tasks

1. Define protocol-v1 `device.quick_action` payload with `eventId`, `deviceId`, `quickActionId`, `catalogVersion`, and `createdAt`.
2. Define an allowlisted quick-action catalog on the server. Reject unknown IDs and stale/unsupported catalog versions.
3. Extend Durable Object storage with an idempotent device-event/message record. Deduplicate by `(device_id, event_id)`.
4. Resolve fixed message text on the server from the catalog; never accept arbitrary text from the small device UI.
5. Notify connected owner dashboard clients with `device.message.created`.
6. Add HTTPS history retrieval and stable message IDs for dashboard reconnect/reload.
7. Add tests for authenticated device role, invalid payloads, unknown action IDs, duplicate events, persistence, offline owner reconnect/history, and live notification.
8. Add protocol documentation and simulator contract tests before firmware networking is implemented.

## Acceptance criteria

- Valid fixed quick action creates exactly one persisted owner-visible message.
- Replaying the same event does not create duplicates.
- Unknown action IDs and unsupported schema/catalog versions are rejected.
- The event is visible to connected dashboard clients and recoverable through history after reconnect.
- Device cannot impersonate the owner role or submit arbitrary free text through this route.
- Existing owner-to-device message and acknowledgement tests remain green.

## Next sprint

Implement the firmware-side bounded outbound event queue and reconnect-safe delivery/acknowledgement behavior, then connect it to the touchscreen quick-action UI after board-specific display/touch initialization is ready.
