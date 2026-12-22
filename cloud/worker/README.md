# SMART HEART Cloud Worker

The Worker is the authorization boundary for owner and device traffic. Owner sign-in is delegated to Cloudflare Access Email OTP; the Worker verifies Access JWTs itself and checks the singleton owner identity in D1. Devices use independent credentials stored as SHA-256 hashes in D1. The same Worker serves the owner dashboard from `web-app/public`, keeping browser API and WebSocket traffic same-origin.

## Local setup

```powershell
npm ci
Copy-Item .dev.vars.example .dev.vars
```

Fill `.dev.vars` with a Cloudflare Access team domain, exact Access application AUD tags, and a long random bootstrap secret. Successful owner/device flows require signed Access JWTs and a migrated D1 database.

## D1 and R2 setup

```powershell
npx wrangler d1 migrations apply smart-heart-db --local
```

Before remote use, create the D1 database and private R2 bucket, replace the placeholder `database_id` in `wrangler.toml` with the actual ID, and apply migrations remotely. The required R2 binding is `MEDIA_BUCKET`; keep the bucket private and do not expose object URLs. Never deploy with the placeholder D1 ID.

## Cloudflare Access setup

1. Create path-scoped self-hosted Access applications on the Worker hostname for `/`, `/api/v1/*`, and `/ws/owner/*`. Apply the same single-owner Email OTP Allow policy to each. Put the exact AUD tag from all three applications into `ACCESS_AUD` as a comma-separated list.
2. Enable Email OTP and allow only the one intended owner email. Do not enable public sign-up or wildcard email domains.
3. Set `ACCESS_TEAM_DOMAIN`, `ACCESS_AUD`, and `OWNER_BOOTSTRAP_SECRET` as Worker settings/secrets.
4. Do not protect `/api/devices/*` or `/ws/device/*` with interactive Access login; those routes use the individual device bearer credential.

## One-time owner bootstrap

After signing in through Access, call:

```http
POST /api/v1/auth/bootstrap
Cf-Access-Jwt-Assertion: <Cloudflare Access JWT>
X-Owner-Bootstrap-Secret: <one-time bootstrap secret>
```

The first successful call creates the singleton owner record. Later calls return HTTP 409. Rotate or remove `OWNER_BOOTSTRAP_SECRET` immediately after bootstrap; do not leave it active as a standing credential.

## Device provisioning

Authenticated owner request:

```http
POST /api/v1/devices
Content-Type: application/json

{ "displayName": "SMART HEART" }
```

The response contains a device ID and a random device credential exactly once. Store it only through the approved protected device-provisioning flow. The database stores only its SHA-256 hash. Do not put it in source control, a URL, browser code, or ordinary unencrypted NVS. Credential rotation and revocation close existing device WebSocket connections; verify the lifecycle response reports `activeConnectionsDisconnected: true`.

## API routes

- `GET /health` — public process health.
- `POST /api/v1/auth/bootstrap` — one-time owner initialization.
- `GET /api/v1/auth/me` — verified owner identity.
- `GET|POST /api/v1/devices` — list/provision owner devices.
- `GET|POST /api/v1/devices/{deviceId}/media` — owner-authorized private JPEG upload and metadata listing (requires private R2 and migration 0005).
- `GET /api/v1/devices/{deviceId}/media/{mediaId}/preview` — owner-authorized private image preview.
- `GET /api/devices/{deviceId}/media/{mediaId}/content` — device-credential-only private JPEG download.
- `GET|POST /api/v1/devices/{deviceId}/messages` — owner-authorized message history/creation.
- `PUT /api/v1/devices/{deviceId}/messages/{messageId}/reaction` — owner-authorized reaction update/removal.
- `GET|POST /api/v1/devices/{deviceId}/time-capsules` — owner-authorized sealed future memories.
- `GET|PUT /api/v1/devices/{deviceId}/config` — owner-authorized versioned settings.
- `GET /api/devices/{deviceId}/config` — device-credential-only configuration sync.
- `GET /api/devices/{deviceId}/quick-actions` — device-credential-only fixed action catalog.
- `GET /ws/owner/devices/{deviceId}` — owner WebSocket protected by Access JWT and D1 ownership check.
- `GET /ws/device/devices/{deviceId}` — device WebSocket protected by the individual device credential.

The device WebSocket supports versioned message/configuration commands and fixed quick-action submissions. The owner WebSocket receives message acknowledgements, device quick-action events, reactions, and configuration acknowledgements.

## Private photo pipeline — current boundary

The dashboard normalizes selected browser photos to JPEG (maximum 4096 pixels on the longest edge and 10 MiB after conversion). The Worker validates JPEG markers/dimensions, calculates SHA-256, stores the image in private R2, and records metadata in D1. It then attempts to enqueue a `command.media` frame in the per-device Durable Object. The command is validated against the D1 media record, stored idempotently, sent to connected device sockets, and replayed after reconnect.

The device-only content route returns the JPEG only after validating the device bearer credential and device/media relationship. The Durable Object accepts monotonic `media.ack` states (`downloading`, `stored`, `displayed`, `failed`) and broadcasts `media.status.updated` to the owner dashboard.

**Important implementation boundary:** the Cloud-side private upload, queue, durable command storage/replay, ACK validation/state persistence, and dashboard state labels exist in source. The ESP32 does not yet parse `command.media`, invoke the authenticated download/storage/display adapter, or emit media ACKs. The existing firmware media-transfer and SD-media-storage classes are not integrated into the connected runtime. Therefore, photo delivery to the physical screen is not end-to-end implemented or verified.

## Transport limits and release gates

- Owner message request bodies are limited to 16 KiB before JSON parsing.
- Device WebSocket inbound frames are limited to 8 KiB; binary frames are rejected.
- Device configuration is versioned; stale writes return HTTP 409.
- The Worker is not production-released until remote D1 migrations, private R2 binding, Access policies, secrets, owner bootstrap, device provisioning, and live authorization tests are complete.
- The ESP32 network runtime remains fail-closed until a concrete protected credential store and approved provisioning/security lifecycle exist. No Wi-Fi/WSS startup, firmware upload, or production Cloud deployment is implied by source implementation.
- Never commit secrets or claim the physical device is connected based only on Worker tests.

## Owner-run production deployment sequence

Run these steps from `cloud/worker` in PowerShell after signing in to the intended Cloudflare account. They create resources in that account; review the account shown by `wrangler whoami` before proceeding.

```powershell
npx wrangler login
npx wrangler whoami
npx wrangler d1 create smart-heart-db
npx wrangler r2 bucket create smart-heart-private-media
```

Copy the D1 database ID returned by Wrangler into the `database_id` field in `wrangler.toml`. Do not paste the ID into source control until you have confirmed it belongs to the intended account. Then apply the remote schema and deploy:

```powershell
npx wrangler d1 migrations apply smart-heart-db --remote
npx wrangler deploy
```

Create the three Cloudflare Access applications and their single-owner Email OTP policies for the deployed Worker hostname before using the owner dashboard. Add the exact team domain and all three AUD tags as Worker secrets/settings:

```powershell
npx wrangler secret put ACCESS_TEAM_DOMAIN
npx wrangler secret put ACCESS_AUD
npx wrangler secret put OWNER_BOOTSTRAP_SECRET
```

Enter values only at Wrangler's interactive prompts; never put them in shell history, source files, or chat. Redeploy after changing Worker bindings/secrets if Wrangler requires it. Then complete the one-time owner bootstrap, rotate/remove the bootstrap secret, and provision the device credential. **This sequence deploys the owner dashboard behind Access; it does not make private memories anonymously public.**

This deployment sequence does not remove the firmware release blocker: Wi-Fi/WSS startup and device photo delivery remain disabled until protected credential provisioning and firmware integration are completed and tested on the physical board. Do not flash the board as part of Cloud deployment.
