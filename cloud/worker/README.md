# SMART HEART Cloud Worker

**Current implementation:** Cloudflare Worker + D1 + Durable Objects + static owner dashboard. Private JPEG storage uses **ImageKit**, not R2. The owner dashboard uses a Worker-managed password session; Cloudflare Access JWT validation remains in the one-time owner-bootstrap route. The source and CI passing do not mean the physical ESP32 is connected or that production release gates are complete.

## Runtime bindings

The Worker expects:

- `DB`: D1 database, with migrations `0001` through `0006` applied.
- `DEVICE_ROOMS`: Durable Object namespace using `DeviceRoom`.
- `ASSETS`: static assets from `web-app/public`.
- `IMAGEKIT_URL_ENDPOINT`: ImageKit URL endpoint (non-secret).
- `IMAGEKIT_PRIVATE_KEY`: ImageKit private API key (Worker secret).
- `ACCESS_TEAM_DOMAIN`, `ACCESS_AUD`, `OWNER_BOOTSTRAP_SECRET`: used only by the one-time owner bootstrap flow. Keep the bootstrap secret out of source control and rotate/remove it after bootstrap.

There is **no R2 binding** in the current Worker configuration. Do not create or configure an R2 bucket for this implementation.

## Local development and validation

From `cloud/worker` in PowerShell:

```powershell
npm ci
npm run typecheck
npm test
node --check ..\..\web-app\public\app.js
```

For local development, copy `.dev.vars.example` to `.dev.vars` and fill it with test-only values. Never commit `.dev.vars` or real credentials.

## D1 setup

The configured database is `smart-heart-db`; its ID is recorded in `wrangler.toml`. Verify the Cloudflare account with `npx wrangler whoami` before any remote operation.

Apply migrations:

```powershell
npx wrangler d1 migrations apply smart-heart-db --local
npx wrangler d1 migrations apply smart-heart-db --remote
```

Migrations create the owner identity, device/configuration/media tables, Time Capsules, owner password/session tables, and login-attempt tracking. Migration `0006` seeds the singleton owner identity as `owner@smart-heart.local`, but **does not create a password**.

### Owner authentication

- `POST /api/v1/auth/setup` initializes the singleton owner's username/password exactly once. It requires the `X-Owner-Bootstrap-Secret` header, same-origin HTTPS, a password of at least 12 characters, and an uninitialized `owner_credentials` row. The Worker generates a random 16-byte salt and stores only a PBKDF2-HMAC-SHA256 hash (310,000 iterations). Setup attempts are rate-limited per hashed client IP. The bootstrap secret is never stored by the dashboard.
- Configure `OWNER_BOOTSTRAP_SECRET` as a Cloudflare Worker secret before first-time setup:

  ```powershell
  npx wrangler secret put OWNER_BOOTSTRAP_SECRET
  ```

  Use a long random value, enter it only on the dashboard's one-time setup screen, and keep it out of Git, shell history, logs, and chat. Once `owner_credentials` exists, the endpoint permanently returns `409`; changing the password later requires a separate authenticated password-change flow.
- `POST /api/v1/auth/login` verifies the configured username/password using PBKDF2-HMAC-SHA256 and a per-owner salt. Accepted iteration counts are bounded by the Worker.
- Successful login creates a random 12-hour session. The browser cookie is HttpOnly, Secure, SameSite=Strict, and the database stores only the SHA-256 hash of the session token.
- Login attempts are rate-limited per hashed client IP.
- `POST /api/v1/auth/logout` revokes the current session.
- `GET /api/v1/auth/me` validates the session.
- No default username/password is embedded in source. The dashboard now exposes the one-time setup form and submits credentials over the same-origin HTTPS Worker API. The Worker derives the password hash server-side and rejects repeat setup after the credential row exists. Do not put a plaintext password or bootstrap secret in a migration, repository, shell history, or chat.

The legacy `POST /api/v1/auth/bootstrap` endpoint still validates a Cloudflare Access JWT and `OWNER_BOOTSTRAP_SECRET` before creating the singleton owner identity; it does not create the password credential row. Migration `0006` already seeds the singleton owner identity, so this legacy route is normally unnecessary. Do not rotate/remove `OWNER_BOOTSTRAP_SECRET` until the dashboard's `/api/v1/auth/setup` flow has successfully created `owner_credentials`; then rotate or remove it to close the one-time setup path.

## Private media storage (ImageKit)

The dashboard sends normalized JPEG files to the Worker. The Worker validates JPEG markers and dimensions, enforces a 10 MiB limit, computes SHA-256, uploads the file to a private ImageKit folder under `/smart-heart/{deviceId}`, and records metadata plus the ImageKit file path in D1. Owner previews use short-lived signed ImageKit URLs. Device downloads are served only after per-device bearer authentication and a device/media ownership check.

Configure the ImageKit private key as a Worker secret:

```powershell
npx wrangler secret put IMAGEKIT_PRIVATE_KEY
```

The URL endpoint is configured as `IMAGEKIT_URL_ENDPOINT` in `wrangler.toml`. Never expose the private key to browser code or commit it to Git.

## API surface

- `GET /health` — public service health.
- `POST /api/v1/auth/bootstrap` — one-time owner identity bootstrap; Access JWT + bootstrap secret required.
- `POST /api/v1/auth/setup` — one-time owner username/password initialization using `OWNER_BOOTSTRAP_SECRET`.
- `POST /api/v1/auth/login` — owner password login.
- `POST /api/v1/auth/logout` — revoke current owner session.
- `GET /api/v1/auth/me` — current owner session.
- `GET|POST /api/v1/devices` — list/provision owner devices. A new device credential is returned once; do not provision the physical device until its protected credential store and provisioning flow are approved.
- `GET|POST /api/v1/devices/{deviceId}/media` — private JPEG listing/upload.
- `GET /api/v1/devices/{deviceId}/media/{mediaId}/preview` — owner-authorized private preview.
- `GET /api/devices/{deviceId}/media/{mediaId}/content` — device-credential-only content download.
- `GET|POST /api/v1/devices/{deviceId}/messages` — message history/creation.
- `PUT /api/v1/devices/{deviceId}/messages/{messageId}/reaction` — update/remove a reaction.
- `GET|POST /api/v1/devices/{deviceId}/time-capsules` — sealed future memories.
- `GET|PUT /api/v1/devices/{deviceId}/config` — versioned owner configuration.
- `GET /api/v1/devices/{deviceId}/health` — live Durable Object connection state and last-seen telemetry.
- `GET /ws/owner/devices/{deviceId}` — owner WebSocket, protected by the owner session.
- `GET /ws/device/devices/{deviceId}` — device WebSocket, protected by the device bearer credential.

## Device and production release gates

Cloud-side media upload, private storage, command queue/replay, and media ACK state handling exist in source. The ESP32 still does not complete the connected media path: parse `command.media`, perform authenticated HTTPS transfer, verify SHA-256, preserve older SD photos, render the gallery, and emit media acknowledgements. Firmware Wi-Fi/WSS startup also remains disabled until protected credential storage and an approved provisioning/recovery process are implemented and verified.

Do not:
- store Wi-Fi passwords or device bearer tokens in ordinary unencrypted Preferences/NVS;
- enable Flash Encryption, Secure Boot, burn eFuses, repartition/erase flash, or format the SD card as an unattended step;
- create a device credential and leave it without a safe provisioning path;
- claim production readiness from source code, a successful Worker test, or a healthy `/health` response alone.

A production release still requires trusted owner credential provisioning, remote D1 migration verification, Worker secret validation, live owner authorization tests, secure device provisioning, connected message/lighting/media acceptance, firmware build validation, and explicit owner approval before flashing the board.
