# Device Quick Actions — Protocol v1

## Purpose

The device has a small touchscreen and does not accept free-text input. It sends a predefined action identifier; the Cloud Worker resolves the identifier to the fixed owner-visible message text.

## Server-owned catalog

- `catalogVersion`: `1`
- `thinking_of_you` → `I'm thinking of you ❤️`
- `miss_you` → `I miss you ❤️`
- `thank_you` → `Thank you for being there for me ❤️`
- `good_night` → `Good night. Sweet dreams ❤️`
- `send_message` → `Send me a message when you can ❤️`

The server catalog is authoritative. Unknown action identifiers and unsupported catalog versions are rejected. Do not send message text from the device.

## Fetching the current catalog

The authenticated device may fetch the server-owned catalog before rendering quick-action buttons:

```http
GET /api/devices/{deviceId}/quick-actions
Authorization: Bearer <DEVICE_TOKEN>
```

Response:

```json
{
  "schemaVersion": 1,
  "catalogVersion": 1,
  "quickActions": [
    { "id": "thinking_of_you", "label": "Thinking of you" },
    { "id": "miss_you", "label": "I miss you" },
    { "id": "thank_you", "label": "Thank you" },
    { "id": "good_night", "label": "Good night" },
    { "id": "send_message", "label": "Message me" }
  ]
}
```

This endpoint requires the device token; the owner API token is not accepted. The label is presentation text only. The server still resolves the action ID to the authoritative message content.

## Device to Cloud WebSocket frame

The device must connect using the authenticated `device` WebSocket role and send:

```json
{
  "type": "device.quick_action",
  "payload": {
    "schemaVersion": 1,
    "eventId": "a UUID generated once for this user action",
    "deviceId": "the bound device identifier",
    "quickActionId": "miss_you",
    "catalogVersion": 1,
    "createdAt": "2026-12-19T21:00:00.000Z"
  }
}
```

Requirements:

- Generate one UUID per physical touchscreen action.
- Persist the event locally before attempting network delivery; retry with the same UUID.
- Do not include arbitrary `content`, sender, or owner identity fields.
- Send only while connected as the authenticated device role.
- `createdAt` is an ISO-8601 timestamp.

## Cloud to device acceptance

A successful event receives:

```json
{
  "type": "device.quick_action.accepted",
  "payload": {
    "schemaVersion": 1,
    "eventId": "same event UUID",
    "messageId": "stable Cloud-generated message UUID",
    "acceptedAt": "2026-12-19T21:00:01.000Z",
    "duplicate": false
  }
}
```

The device may remove the event from its outbound retry queue only after receiving this acknowledgement. If the same event is replayed, Cloud returns the same `messageId` with `duplicate: true`.

## Cloud to owner dashboard

Connected owner-role WebSocket clients receive:

```json
{
  "type": "device.message.created",
  "payload": {
    "schemaVersion": 1,
    "eventId": "device event UUID",
    "deviceId": "bound device identifier",
    "messageId": "stable Cloud-generated message UUID",
    "createdAt": "device event timestamp",
    "receivedAt": "Cloud receipt timestamp",
    "sender": "SMART HEART Device",
    "content": "I miss you ❤️",
    "delivery": "delivered",
    "source": "device",
    "quickActionId": "miss_you",
    "catalogVersion": 1
  }
}
```

The same message is persisted in the DeviceRoom message history and is recoverable through the authenticated owner endpoint `GET /api/v1/devices/{deviceId}/messages` after dashboard reconnect.

## Error behavior

- Malformed payload, unknown action ID, stale catalog version, wrong device ID, or invalid timestamp: `error / invalid_quick_action`.
- Event ID reused with a different payload: rejected; never create a second message.
- A missing dashboard connection does not prevent persistence. Dashboard history is the recovery mechanism.

## Security boundary

Only the authenticated device WebSocket role may submit quick actions. The Cloud Worker maps the action ID to text. Device-originated message text is never trusted because the device does not send it.
