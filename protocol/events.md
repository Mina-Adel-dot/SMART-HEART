# Event Transport Contract — Protocol v1

This is a transport-neutral logical contract. The final broker/provider mapping is selected in a cloud architecture decision record. The topic names below are the canonical MQTT mapping if MQTT is selected.

## Topic namespace

- smart-heart/v1/devices/{deviceId}/commands/message
- smart-heart/v1/devices/{deviceId}/commands/mood
- smart-heart/v1/devices/{deviceId}/commands/pulse
- smart-heart/v1/devices/{deviceId}/commands/media
- smart-heart/v1/devices/{deviceId}/events/ack
- smart-heart/v1/devices/{deviceId}/events/status
- smart-heart/v1/devices/{deviceId}/events/media

The device may subscribe only to its own command namespace and publish only to its own event namespace. Enforce this in broker ACLs or the equivalent authorization layer.

## Delivery and acknowledgement

1. Cloud creates a command with a stable eventId and persists it before attempting delivery.
2. Device validates schemaVersion, deviceId, payload bounds, and command-specific constraints.
3. Device deduplicates by eventId (and messageId for durable messages) using a bounded persistent or recoverable record.
4. Device applies the command, persists durable state when applicable, then publishes an acknowledgement.
5. Cloud marks the command accepted/delivered only after a valid acknowledgement. A timeout causes retry with the same eventId, not a new logical command.
6. A duplicate command must not create a duplicate message or replay a non-idempotent action.
7. Message read status is a separate acknowledgement/state transition from message delivery.

## Acknowledgement envelope

Required fields: schemaVersion, eventId (the original command ID), deviceId, receivedAt, status. Status values: accepted, rejected, applied, failed. Optional errorCode is a short machine-readable code; never include secrets or personal message content in error details.

## Retained state

Mood and pulse are desired state, not an unbounded event history. Cloud stores the latest desired state and republishes it after device reconnect. Device reports its applied state in status/ack events.

## Media

Media transfer is out-of-band over HTTPS. The control channel carries only mediaId, metadata, content hash, byte length, dimensions/duration, and an expiring scoped download instruction. Device downloads in bounded chunks to a temporary file, verifies length and SHA-256, then atomically promotes it into the local archive.

## Transport decision

MQTT is a candidate, not yet selected. The schema and logical semantics must remain reusable if the final provider uses HTTPS/WebSocket or a managed realtime database.
