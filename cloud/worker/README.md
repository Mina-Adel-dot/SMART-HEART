# SMART HEART Cloudflare Worker

**Status:** Initial implementation committed; local runtime tests pending.

## Prerequisites

- Node.js 20 or later
- npm
- A Cloudflare account is only needed for deployment; local development uses Wrangler.

## Local setup

From this directory:

```powershell
npm install
Copy-Item .dev.vars.example .dev.vars
```

Replace both placeholder values in `.dev.vars` with separate long random secrets. Do not commit `.dev.vars`.

Start the local Worker:

```powershell
npm run dev
```

Health check:

```powershell
Invoke-RestMethod http://localhost:8787/health
```

Create a message (use the API_TOKEN value from your local .dev.vars):

```powershell
$headers = @{ Authorization = "Bearer YOUR_API_TOKEN"; "Idempotency-Key" = [guid]::NewGuid().ToString() }
$body = @{ sender = "Mina"; content = "Every message brings you closer." } | ConvertTo-Json
Invoke-RestMethod -Method Post -Uri http://localhost:8787/api/devices/demo-heart/messages -Headers $headers -ContentType "application/json" -Body $body
```

List the latest messages:

```powershell
Invoke-RestMethod http://localhost:8787/api/devices/demo-heart/messages -Headers $headers
```

## Routes

- `GET /health` — process health.
- `POST /api/devices/{deviceId}/messages` — validate and persist a message command.
- `GET /api/devices/{deviceId}/messages` — retrieve up to 100 recent messages.
- `GET /ws/devices/{deviceId}?role=device` — device WebSocket; requires `DEVICE_TOKEN`.
- `GET /ws/devices/{deviceId}?role=web` — web-side WebSocket; requires `API_TOKEN`.

The browser must not contain either secret. The web API token is for local/server-side integration only. A real web login/session and per-device credential provisioning are required before public deployment. The current single DEVICE_TOKEN is a local MVP gate, not the final per-device identity design.

## WebSocket frames

Device command:

```json
{
  "type": "command.message",
  "payload": {
    "schemaVersion": 1,
    "eventId": "generated-uuid",
    "deviceId": "demo-heart",
    "messageId": "generated-uuid",
    "createdAt": "2026-12-08T12:00:00.000Z",
    "sender": "Mina",
    "content": "Hello",
    "delivery": "pending"
  }
}
```

Device acknowledgement:

```json
{
  "type": "ack",
  "payload": {
    "schemaVersion": 1,
    "eventId": "the-original-command-eventId",
    "deviceId": "demo-heart",
    "receivedAt": "2026-12-08T12:00:01.000Z",
    "status": "accepted"
  }
}
```

Valid ACK statuses: `accepted`, `rejected`, `applied`, `failed`.

## Important limitations

- Authentication is a temporary single-device development gate. Do not deploy publicly with shared prototype credentials.
- The Worker persists commands before delivery. Pending commands are replayed when a device reconnects.
- The first implementation supports text messages only. Mood/pulse state and R2 media transfer are not implemented yet.
- WebSocket delivery is best-effort; the persisted command list is the recovery source.
- ESP32 WSS/TLS, reconnect behavior, and memory use remain **HARDWARE PENDING**.
- No automated test or successful deployment is claimed yet.
