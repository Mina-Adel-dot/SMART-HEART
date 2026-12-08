# ADR-002: Single-Owner Identity, Data Model, and API

- **Status:** Proposed design for review
- **Date:** 2026-12-08
- **Decision scope:** MVP account ownership, persistence boundaries, and HTTP/WebSocket API
- **Depends on:** [ADR-001: Cloud Runtime and Realtime Transport](ADR-001-CLOUD-RUNTIME.md)

## 1. Decision summary

SMART HEART MVP uses a **Single Owner** access model:

- One owner account controls the SMART HEART device(s) registered to that account.
- Each device record has exactly one `owner_id`.
- No guests, invitations, shared access, roles, or public registration.
- The first owner account is created through a one-time, protected bootstrap flow.
- Browser-owner authentication and ESP32 device authentication are separate.
- A browser session never grants device-level credentials, and a device credential never grants owner-dashboard access.

The cloud runtime remains the one selected in ADR-001:

- Cloudflare Workers: API and authorization boundary.
- Cloudflare D1: owner identity, sessions, and device registry.
- One Durable Object with SQLite per device: messages, acknowledgements, desired state, presence, and device-scoped media metadata.
- Cloudflare R2: binary media objects.
- WebSockets: realtime command delivery and events; HTTPS remains the durable recovery/API path.

Neon PostgreSQL and EMQX are **not** part of this design. They are not needed for the currently accepted Cloudflare architecture.

## 2. Ownership and authorization rules

1. The D1 `owner_accounts` table is a singleton for this product deployment (primary key constrained to `1`).
2. Every device has one non-null `owner_id` referencing that owner.
3. Every owner API request must authenticate the session and verify that the requested device belongs to the authenticated owner.
4. The device authenticates using its own independently revocable high-entropy credential.
5. Device requests are authorized only for that device's own ID and DeviceRoom.
6. No endpoint accepts an owner ID from the browser as proof of ownership. The server derives the owner from the authenticated session.
7. Bootstrap is allowed only while no owner exists and requires a one-time deployment secret. After successful creation, further bootstrap attempts return `409 owner_already_initialized`.
8. Public self-registration, guest access, invitations, and role assignment are out of scope for MVP.

The singleton owner is a deliberate MVP constraint. If the product later becomes a multi-customer service, the account model must be redesigned explicitly rather than silently removing the singleton constraint.

## 3. Persistence boundaries

### 3.1 Cloudflare D1 — identity and device registry

D1 contains small, account-level records only. It does not store message bodies or media bytes.

#### `owner_accounts`

| Column | Type | Rules |
|---|---|---|
| `id` | INTEGER | Primary key; CHECK (`id = 1`) |
| `email` | TEXT | NOT NULL, UNIQUE, normalized lowercase |
| `password_hash` | TEXT | NOT NULL; encoded password hash, never plaintext |
| `password_salt` | TEXT | NOT NULL |
| `password_algorithm` | TEXT | NOT NULL; versioned algorithm identifier |
| `status` | TEXT | `active` or `disabled` |
| `created_at` | TEXT | UTC RFC 3339 timestamp |
| `updated_at` | TEXT | UTC RFC 3339 timestamp |

Password hashing must use a vetted password-hashing implementation and a versioned algorithm. Do not use a plain SHA-256 password hash. The exact implementation and Worker CPU characteristics must be validated before enabling public login.

#### `owner_sessions`

| Column | Type | Rules |
|---|---|---|
| `id` | TEXT | UUID primary key |
| `owner_id` | INTEGER | NOT NULL, FK to `owner_accounts.id` |
| `token_hash` | TEXT | NOT NULL, UNIQUE; never store raw session token |
| `created_at` | TEXT | UTC timestamp |
| `expires_at` | TEXT | UTC timestamp |
| `last_seen_at` | TEXT | UTC timestamp |
| `revoked_at` | TEXT | Nullable UTC timestamp |

#### `devices`

| Column | Type | Rules |
|---|---|---|
| `id` | TEXT | Primary key; protocol-compatible device ID |
| `owner_id` | INTEGER | NOT NULL, FK to `owner_accounts.id` |
| `display_name` | TEXT | NOT NULL |
| `credential_hash` | TEXT | NOT NULL; hash of a device-specific random credential |
| `credential_version` | INTEGER | NOT NULL, starts at 1; increments on rotation |
| `created_at` | TEXT | UTC timestamp |
| `last_seen_at` | TEXT | Nullable UTC timestamp |
| `revoked_at` | TEXT | Nullable UTC timestamp |

The scalar `owner_id` on each device enforces one owner per device. Do not create a many-to-many sharing table.

### 3.2 Durable Object SQLite — per-device operational data

Each `DeviceRoom` owns only the data for its own `deviceId`.

#### `messages`

| Column | Type | Rules |
|---|---|---|
| `event_id` | TEXT | Primary key; UUID |
| `message_id` | TEXT | NOT NULL, UNIQUE; UUID |
| `idempotency_key` | TEXT | NOT NULL; unique per device |
| `device_id` | TEXT | NOT NULL; must match the DeviceRoom identity |
| `created_at` | TEXT | NOT NULL, UTC timestamp |
| `sender` | TEXT | Optional, max 80 Unicode code points |
| `content` | TEXT | NOT NULL, 1–2,000 Unicode code points |
| `delivery` | TEXT | `pending`, `delivered`, or `read` |
| `ack_status` | TEXT | Nullable: `accepted`, `rejected`, `applied`, `failed` |
| `ack_received_at` | TEXT | Nullable UTC timestamp |
| `read_at` | TEXT | Nullable UTC timestamp |

Required indexes:
- Unique index on `(device_id, idempotency_key)`.
- Index on `(device_id, created_at DESC, message_id DESC)` for stable history pagination.
- Index on `(device_id, delivery, created_at)` for pending/unread queries.

The current implementation already has a `messages` table, a unique idempotency index, and an ACK lifecycle. This ADR extends and formalizes that model; it does not claim all listed columns or indexes are implemented yet.

#### `device_state`

One singleton row per DeviceRoom:
- `id INTEGER PRIMARY KEY CHECK (id = 1)`
- `mood_json TEXT`
- `pulse_json TEXT`
- `revision INTEGER NOT NULL DEFAULT 0`
- `updated_at TEXT NOT NULL`

Mood and pulse are **desired state**, not an unbounded event history. On reconnect, the device receives the latest state revision and applies it if newer than its local revision.

#### `device_status`

One latest-status row per DeviceRoom:
- `id INTEGER PRIMARY KEY CHECK (id = 1)`
- `online INTEGER NOT NULL`
- `reported_at TEXT NOT NULL`
- `firmware_version TEXT NOT NULL`
- `protocol_version INTEGER NOT NULL`
- `wifi_rssi_dbm INTEGER`
- `free_heap_bytes INTEGER`
- `sd_ready INTEGER`
- `uptime_seconds INTEGER`

The online flag is derived from authenticated connection lifecycle/heartbeat, not from a browser-supplied value.

#### `media_assets`

Metadata only; file bytes live in R2:
- `media_id TEXT PRIMARY KEY`
- `r2_key TEXT NOT NULL UNIQUE`
- `mime_type TEXT NOT NULL`
- `byte_length INTEGER NOT NULL`
- `sha256 TEXT NOT NULL`
- `width INTEGER`, `height INTEGER`, `duration_ms INTEGER` (nullable)
- `upload_status TEXT NOT NULL`
- `created_at TEXT NOT NULL`
- `downloaded_at TEXT` (nullable)

Media upload/download must use short-lived scoped HTTPS URLs, bounded chunks, a temporary device file, and length + SHA-256 verification before atomic promotion into the local archive.

## 4. Authentication model

### Owner browser session

- Bootstrap creates the single owner account once.
- Login validates the email/password and creates a cryptographically random opaque session token.
- Store only the token hash in D1.
- Return the raw token only in a `Secure; HttpOnly; SameSite=Lax` cookie.
- Use CSRF protection and strict allowed-origin checks for cookie-authenticated state-changing requests.
- Logout revokes the current session.
- All owner routes derive owner identity from the validated session.

### Device identity

- Each device receives a unique random credential during a protected provisioning step.
- Store only its hash in D1.
- Send it as a Bearer credential from firmware over TLS.
- Never put it in a URL, WebSocket query parameter, source code, or logs.
- Support credential rotation and revocation.
- Do not use the current global `DEVICE_TOKEN` as the production identity model.

### WebSocket authorization

The client does not choose its role with a query-string `role` parameter. The Worker derives the role from the credential presented:
- Valid owner session cookie -> owner-side WebSocket.
- Valid device Bearer credential -> device-side WebSocket.

A device can join only its own DeviceRoom. An owner can join only a DeviceRoom whose D1 `owner_id` matches the authenticated owner.

## 5. HTTP API — version 1

All API routes are under `/api/v1`. All timestamps are UTC RFC 3339. JSON request bodies are UTF-8. Unknown fields should be rejected for protocol payloads.

### Authentication

| Method | Route | Auth | Purpose |
|---|---|---|---|
| POST | `/api/v1/auth/bootstrap` | One-time setup secret | Create the first and only owner |
| POST | `/api/v1/auth/login` | Public, rate-limited | Create owner session |
| POST | `/api/v1/auth/logout` | Owner session | Revoke current session |
| GET | `/api/v1/auth/me` | Owner session | Return current owner identity |

Bootstrap request (setup secret supplied in a dedicated header, never in the URL):
```json
{
  "email": "owner@example.com",
  "password": "a-strong-owner-password"
}
```
Bootstrap is disabled after the owner row exists.

### Device and status

| Method | Route | Auth | Purpose |
|---|---|---|---|
| GET | `/api/v1/devices` | Owner session | List devices owned by the current owner |
| GET | `/api/v1/devices/{deviceId}` | Owner session | Device details |
| GET | `/api/v1/devices/{deviceId}/status` | Owner session | Latest device status |
| GET | `/api/v1/devices/{deviceId}/state` | Owner session | Latest desired mood/pulse state |

Every route must verify ownership in D1 before accessing the corresponding DeviceRoom.

### Messages

| Method | Route | Auth | Purpose |
|---|---|---|---|
| POST | `/api/v1/devices/{deviceId}/messages` | Owner session | Create and persist a message |
| GET | `/api/v1/devices/{deviceId}/messages` | Owner session | List message history |
| GET | `/api/v1/devices/{deviceId}/messages/{messageId}` | Owner session | Read one message |

Create-message request:
```http
POST /api/v1/devices/demo-heart/messages
Authorization: session cookie
Idempotency-Key: <new UUID>
Content-Type: application/json
```
```json
{
  "sender": "Owner",
  "content": "Every message brings you closer."
}
```

Rules:
- `content` is required and limited to 2,000 Unicode code points.
- `sender` is optional and limited to 80 Unicode code points.
- The Worker validates owner access, validates the payload, and persists the message before attempting realtime delivery.
- Reusing the same idempotency key with the same normalized payload returns the original result without creating a second message.
- Reusing the key with a different payload returns `409 idempotency_key_reused_with_different_payload`.
- If the device is offline, the message remains pending and is replayed after reconnect.
- History uses cursor pagination, with a maximum page size of 100; do not use offset pagination for an actively changing archive.

### Mood and pulse controls

| Method | Route | Auth | Purpose |
|---|---|---|---|
| PUT | `/api/v1/devices/{deviceId}/state/mood` | Owner session | Replace desired mood |
| PUT | `/api/v1/devices/{deviceId}/state/pulse` | Owner session | Replace desired pulse configuration |

These endpoints validate the existing Protocol v1 mood/pulse schemas, persist the latest desired state and increment its revision before notifying the device. Repeated PUTs with the same desired state should be safe. Reconnect sends the latest state, not every historical intermediate state.

### Media

| Method | Route | Auth | Purpose |
|---|---|---|---|
| POST | `/api/v1/devices/{deviceId}/media/upload-intents` | Owner session | Create a short-lived scoped R2 upload instruction |
| POST | `/api/v1/devices/{deviceId}/media/{mediaId}/complete` | Owner session | Finalize and verify uploaded metadata |
| GET | `/api/v1/devices/{deviceId}/media` | Owner session | List media metadata |
| POST | `/api/v1/devices/{deviceId}/media/{mediaId}/download-intent` | Device credential | Obtain short-lived device download instruction |

Binary media never travels through WebSocket frames. The device downloads in bounded chunks, verifies byte length and SHA-256, writes to a temporary file, then atomically promotes the file.

## 6. WebSocket contract

Canonical endpoint:
`GET /ws/devices/{deviceId}`

The Worker derives whether the connection is an owner or device from its authentication credential; it does not trust a caller-supplied `role` query parameter.

### Cloud -> device

- `command.message`: existing Protocol v1 message payload.
- `state.mood`: latest desired mood and revision.
- `state.pulse`: latest desired pulse and revision.
- `media.available`: media metadata and a short-lived HTTPS download instruction only.

### Device -> cloud

- `ack`: existing acknowledgement envelope with original `eventId`.
- `device.status`: existing Protocol v1 device status schema.
- `message.read`: messageId + deviceId + readAt; this event must be added to the versioned protocol schema before implementation.

### Owner-side realtime events

- `message.acknowledged`
- `device.status.updated`
- `device.state.updated`
- `media.upload.completed`

WebSocket is best-effort notification, not the only source of truth. On reconnect, the owner app refreshes status/history through HTTPS and the device receives pending messages plus the latest desired state.

## 7. Standard response and errors

Success responses use JSON and `Cache-Control: no-store`. Errors use a stable envelope:
```json
{
  "error": {
    "code": "device_not_found",
    "message": "The requested device was not found.",
    "requestId": "uuid"
  }
}
```

Expected status codes:
- `200`: successful read or idempotent replay.
- `201`: resource created.
- `202`: accepted for asynchronous processing, where appropriate.
- `400`: malformed JSON or invalid payload.
- `401`: missing/invalid authentication.
- `403`: authenticated owner does not own the requested device.
- `404`: resource not found.
- `409`: bootstrap already completed, idempotency conflict, or state conflict.
- `413`: payload too large.
- `429`: rate limit exceeded.
- `500/503`: unexpected or unavailable service.

Do not return stack traces, credentials, private R2 URLs, or message contents in error details.

## 8. Required security controls

- Strict CORS allowlist for the actual web-app origin; never wildcard credentialed requests.
- Secure, HttpOnly, SameSite cookie and CSRF protection.
- Rate limits for bootstrap, login, message creation, and media-intent creation.
- Per-device credentials with hash-at-rest, rotation, and revocation.
- Authorization check on every owner route; never rely on an untrusted `deviceId` alone.
- Payload size and string-length limits, schema validation, and content-type checks.
- No secrets in Vercel browser bundles, firmware source, URLs, or logs.
- Do not log message content or authentication tokens.
- Short-lived scoped media URLs and hash verification.
- WebSocket frame-size limits, role isolation, duplicate-safe ACK processing, and reconnect replay.

## 9. Gaps in the current implementation

The current Worker is an initial text-message prototype, not the completed Single Owner API:

1. `API_TOKEN` and `DEVICE_TOKEN` are global development secrets, not owner sessions and per-device credentials.
2. The current Worker routes messages and WebSockets but does not verify an owner-to-device relationship.
3. The current `messages` table persists text messages and ACK state; owner/session/device registry tables are not implemented.
4. Mood/pulse desired-state persistence is not implemented.
5. Device status ingestion and status API are not implemented.
6. R2 media upload/download is not implemented.
7. The current WebSocket role is selected by a query parameter; production authorization must derive the role from the validated credential.
8. The current message history endpoint returns up to 100 records without cursor pagination.
9. A dedicated `message.read` event/schema is required to transition a message to `read`.

These are implementation tasks, not completed features. Existing protocol schemas and message validation remain the baseline; changes must be versioned and tested across cloud, web, firmware, and simulator.

## 10. Implementation sequence

1. Add D1 migrations for owner, sessions, and device registry.
2. Implement one-time owner bootstrap, login/logout, session validation, and password-hash verification.
3. Implement device provisioning, per-device credential hashing, rotation, and revocation.
4. Add ownership checks to all current message and WebSocket routes; remove query-parameter role trust.
5. Version and normalize the message API, add cursor pagination, and add tests for idempotency and authorization.
6. Add device status persistence and latest desired mood/pulse state.
7. Add the read event/schema and end-to-end delivery/read state tests.
8. Add R2 upload/download intents and bounded device-side transfer.
9. Add simulator integration tests for owner -> Worker -> DeviceRoom -> device -> ACK -> owner.
10. Re-check Cloudflare free-tier limits and cost controls before deployment; do not claim unlimited or unconditionally free operation.

## 11. Acceptance criteria

- Exactly one owner account can be initialized for this deployment.
- A second bootstrap attempt is rejected.
- Unauthenticated requests cannot list devices or messages.
- The owner can access only devices whose `owner_id` matches the authenticated owner.
- A device credential can access only its own DeviceRoom.
- Revoked sessions and device credentials stop working.
- Duplicate message POSTs with the same idempotency key do not create duplicate records.
- A failed/offline delivery leaves the message pending and reconnect replays it.
- A valid device ACK updates delivery state; a separate read event updates it to `read`.
- No media binary is sent through a WebSocket.
- Automated tests cover authentication, ownership authorization, replay, ACK transitions, pagination, and malformed payloads.

---

**Review note:** This is a proposed architecture and API contract. It does not claim that D1, owner authentication, per-device provisioning, mood/pulse persistence, media transfer, or the new API routes are implemented or verified.
