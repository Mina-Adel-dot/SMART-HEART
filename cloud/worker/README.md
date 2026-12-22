# SMART HEART Cloud Worker

The Worker is the authorization boundary for owner and device traffic. Owner sign-in is delegated to Cloudflare Access Email OTP; the Worker verifies Access JWTs itself and checks the singleton owner identity in D1. Devices use independent credentials stored as SHA-256 hashes in D1. The same Worker serves the owner dashboard from `web-app/public`, keeping browser API and WebSocket traffic same-origin.

## Local setup

```powershell
npm ci
Copy-Item .dev.vars.example .dev.vars
```

Fill `.dev.vars` with a Cloudflare Access team domain, exact Access application AUD tag, and a long random bootstrap secret. A local test environment can exercise unauthenticated rejection paths; successful owner/device flows require signed Access JWTs and a migrated D1 database.

## D1 migration

```powershell
npx wrangler d1 migrations apply smart-heart-db --local
```

Before remote use, create the D1 database and replace the placeholder `database_id` in `wrangler.toml` with the actual ID, then apply migrations remotely. Never deploy with the placeholder ID.

## Cloudflare Access setup

1. Create path-scoped self-hosted Access applications on the Worker hostname for `/`, `/api/v1/*`, and `/ws/owner/*`. Apply the same single-owner Email OTP Allow policy to each. Put the exact AUD tag from all three applications into `ACCESS_AUD` as a comma-separated list. The dashboard shell is protected at `/`; its static JS/CSS assets contain no owner data. Do not protect `/api/devices/*` or `/ws/device/*` with interactive Access: those device routes are authenticated by the Worker using the individual device credential.
2. Enable Email OTP.
3. Add an Allow policy for the one intended owner email only.
4. Set `ACCESS_TEAM_DOMAIN` and the comma-separated exact `ACCESS_AUD` values for the three owner-facing Access applications as Worker secrets/vars.
5. Set `OWNER_BOOTSTRAP_SECRET` as a Worker secret.
6. Keep the Access policy narrow; do not allow public sign-up or wildcard email domains.

## One-time owner bootstrap

After signing in through Access, call:

```http
POST /api/v1/auth/bootstrap
Cf-Access-Jwt-Assertion: <Cloudflare Access JWT>
X-Owner-Bootstrap-Secret: <one-time bootstrap secret>
```

The first successful call creates the singleton owner record. Later bootstrap calls return HTTP 409. After bootstrap succeeds, rotate or remove `OWNER_BOOTSTRAP_SECRET` in the Worker configuration; do not leave the bootstrap secret active as a standing credential.

## Device provisioning

Authenticated owner request:

```http
POST /api/v1/devices
Content-Type: application/json

{ "displayName": "SMART HEART" }
```

The response contains a device ID and a random device credential exactly once. Store the credential securely in device provisioning. The database stores only its SHA-256 hash. Do not put it in source control, a URL, or browser code. Credential rotation and revocation close existing device WebSocket connections around the credential-state change. The lifecycle response includes `activeConnectionsDisconnected`; verify it is `true` before treating the operation as fully complete.

## API routes

- `GET /health` — public process health.
- `POST /api/v1/auth/bootstrap` — one-time owner initialization.
- `GET /api/v1/auth/me` — verified owner identity.
- `GET /api/v1/devices` — devices bound to the owner.
- `POST /api/v1/devices` — provision a device; credential is returned once.
- `GET|POST /api/v1/devices/{deviceId}/media` — owner-authorized private JPEG upload and metadata listing (requires private R2 binding and migration 0005).
- `GET /api/v1/devices/{deviceId}/media/{mediaId}/preview` — owner-authorized private image preview.
- `GET /api/devices/{deviceId}/media/{mediaId}/content` — device-credential-only private JPEG download; does not itself queue or acknowledge display.
- `GET|POST /api/v1/devices/{deviceId}/messages` — owner-authorized message history/creation.
- `PUT /api/v1/devices/{deviceId}/messages/{messageId}/reaction` — owner-authorized message reaction update/removal.
- `GET|POST /api/v1/devices/{deviceId}/time-capsules` — owner-authorized sealed future memories; locked content is omitted from list responses.
- `GET|PUT /api/v1/devices/{deviceId}/config` — owner-authorized versioned settings; PUT uses optimistic concurrency and pushes live configuration to connected devices.
- `GET /api/devices/{deviceId}/config` — device-credential-only configuration sync for reconnect/offline catch-up.
- `GET /api/devices/{deviceId}/quick-actions` — device-credential-only fixed action catalog.
- `GET /ws/owner/devices/{deviceId}` — owner WebSocket protected by Access JWT and D1 ownership check.
- `GET /ws/device/devices/{deviceId}` — device WebSocket; excluded from Access login and protected by the individual device credential.

The device WebSocket supports versioned message commands/ACKs, remote configuration commands/ACKs, and fixed quick-action submissions/acceptances. The owner WebSocket receives message ACKs, device quick-action events, message reaction updates, and configuration acknowledgements.

## Transport limits and credential lifecycle

- Owner message request bodies are limited to 16 KiB before JSON parsing.
- Device WebSocket inbound frames are limited to 8 KiB; binary frames are rejected.
- Device configuration is versioned in D1; stale writes return HTTP 409. A device can retrieve the committed version after reconnecting.
- Device credential rotation and revocation close active device WebSocket sessions. If the lifecycle response reports `activeConnectionsDisconnected: false`, verify the connection is closed before relying on the change.

## Release gates

The Worker is not production-released until the D1 migration is applied remotely, Access and secrets are configured, a real owner bootstrap and device provisioning are completed, and live authorization tests pass. Never commit secrets or claim the physical device is connected based only on Worker tests.

## Private photo storage (implementation stage)

Create a private Cloudflare R2 bucket named smart-heart-private-media in the same account as this Worker. The Worker binding is MEDIA_BUCKET; do not enable public access or expose object URLs. Apply migration 0005_device_media.sql to the intended D1 database before using the media routes.

The dashboard normalizes selected browser photos to JPEG (maximum 4096 pixels on the longest edge and 10 MiB after conversion). The Worker checks JPEG markers and dimensions, calculates SHA-256, stores the object in the private bucket, and records metadata in D1. The device-only content route returns the JPEG only after validating the device bearer credential and device/media relationship.

**Important:** this stage provides private upload, dashboard preview, and an authenticated device download endpoint. It does not yet queue media over WebSocket, implement device-side HTTP transfer/SD persistence/JPEG decoding, or acknowledge that a photo was displayed. The dashboard explicitly labels device delivery as pending. Do not treat this stage as end-to-end image delivery.


## Device photo command protocol v1

A successful private JPEG upload attempts to enqueue a `command.media` frame in the per-device Durable Object. The command carries the media/event UUID, device ID, JPEG MIME type, bounded byte size, SHA-256, creation time, and a relative device-only download path. The Durable Object validates the matching D1 media record, persists an idempotent command row, sends to connected device sockets, and replays pending commands after reconnect.

The device must download only over the existing authenticated HTTPS endpoint using its device bearer credential, verify exact content length and SHA-256 before promotion, persist under a temporary SD filename and atomically promote only after verification, decode JPEG within the 320x240 display bounds, and send `media.ack` states (`downloading`, `stored`, `displayed`, or `failed`). The Worker accepts monotonic state transitions and broadcasts `media.status.updated` to owner dashboard sockets.

**Current implementation boundary:** Cloud-side command queue, durable replay, ACK validation/state persistence, and dashboard state labels are implemented in this branch. ESP32-side authenticated download, SD media file adapter, JPEG decode/render, and ACK emission are not yet implemented. The device runtime also remains fail-closed pending protected credential provisioning; no network startup or board upload is enabled by this change.
