# SMART HEART Cloudflare Worker

**Status:** Initial message API and Durable Object are implemented. D1 owner/device schema is added; owner authentication and production device credentials are not implemented yet.

## Prerequisites

- Node.js 20 or later
- npm
- A Cloudflare account is needed to create the remote D1 database and deploy. Local development uses Wrangler.

## Local setup

From this directory:

```powershell
npm install
Copy-Item .dev.vars.example .dev.vars
```

Replace both placeholder values in `.dev.vars` with separate long random secrets. Do not commit `.dev.vars`.

Start the Worker locally:

```powershell
npm run dev
```

Health check:

```powershell
Invoke-RestMethod http://localhost:8787/health
```

## D1 database

The first migration is in `migrations/0001_owner_identity.sql`. It creates:

- `owner_accounts` — singleton owner row (ID must equal 1).
- `owner_sessions` — hashed opaque session tokens, expiry and revocation metadata.
- `devices` — one owner per device, hashed device credential and rotation version.

The migration creates no owner, session, or device records. Bootstrap must create the first owner through the protected API flow.

For local development, apply the migration from this directory:

```powershell
npx wrangler d1 migrations apply smart-heart-db --local
```

Before remote deployment, create the D1 database and replace the placeholder `database_id` in `wrangler.toml` with the database ID returned by Wrangler:

```powershell
npx wrangler d1 create smart-heart-db
npx wrangler d1 migrations apply smart-heart-db --remote
```

Do not deploy with the all-zero placeholder database ID. Keep the generated database ID in the project configuration; never put credentials or session tokens in source control.

## Existing development message API

Create a message (use the `API_TOKEN` value from your local `.dev.vars`):

```powershell
$headers = @{ Authorization = "Bearer YOUR_API_TOKEN"; "Idempotency-Key" = [guid]::NewGuid().ToString() }
$body = @{ sender = "Mina"; content = "Every message brings you closer." } | ConvertTo-Json
Invoke-RestMethod -Method Post -Uri http://localhost:8787/api/devices/demo-heart/messages -Headers $headers -ContentType "application/json" -Body $body
```

List the latest messages:

```powershell
Invoke-RestMethod http://localhost:8787/api/devices/demo-heart/messages -Headers $headers
```

## Current routes

- `GET /health` — process health.
- `POST /api/devices/{deviceId}/messages` — validate and persist a message command.
- `GET /api/devices/{deviceId}/messages` — retrieve up to 100 recent messages.
- `GET /ws/devices/{deviceId}?role=device` — device WebSocket; requires `DEVICE_TOKEN`.
- `GET /ws/devices/{deviceId}?role=web` — web-side WebSocket; requires `API_TOKEN`.

The browser must not contain either secret. The web API token is for local/server-side integration only. A real web login/session and per-device credential provisioning are required before public deployment. The current single `DEVICE_TOKEN` is a local MVP gate, not the final per-device identity design.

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

- The D1 schema is in place, but bootstrap, login, session validation/revocation, and owner-to-device authorization are not implemented yet.
- The password-hashing implementation must be selected and validated against Cloudflare Workers CPU/runtime constraints before public login is enabled. Never use plain SHA-256 for passwords.
- Authentication is still a temporary development gate. Do not deploy publicly with shared prototype credentials.
- The Worker persists commands before delivery. Pending commands are replayed when a device reconnects.
- The first implementation supports text messages only. Mood/pulse state and R2 media transfer are not implemented yet.
- WebSocket delivery is best-effort; the persisted command list is the recovery source.
- ESP32 WSS/TLS, reconnect behavior, and memory use remain **HARDWARE PENDING**.
- This migration has been checked with SQLite constraint tests; it has not yet been applied to a Cloudflare D1 instance.
