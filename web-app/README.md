# SMART HEART Owner Dashboard

**Status:** The owner dashboard source includes device management, messages, reactions, Time Capsules, Memory Timeline search/filters, remote configuration, Device Health, and private photo upload/gallery UI. Full production integration and physical device acceptance remain incomplete. See [current engineering status](../docs/implementation/CURRENT-STATUS-2026-12-29.md).

## Deployment model

The dashboard is served as static assets by the same Cloudflare Worker origin. Browser API and WebSocket requests remain same-origin, and device credentials are never stored in browser code.

Static files:
- `public/index.html`
- `public/styles.css`
- `public/app.js`

The Worker asset binding points to `web-app/public`. The dashboard has no client-side framework or runtime package dependencies.

## Implemented in dashboard source

- Owner session validation through `GET /api/v1/auth/me`.
- Device listing, selection, provisioning, and one-time credential rotation display.
- Owner-to-device free-text message composer, message history, and delivery/ACK status.
- Live owner WebSocket for message acknowledgements, device quick actions, media status, and configuration acknowledgements.
- Inbox message timeline grouped by local calendar day.
- Message reactions: heart, love, hug, kiss, and sparkles; selecting the active reaction removes it.
- Time Capsules with future unlock times; sealed content is not returned by the list API until unlocked.
- Versioned remote lighting, ambient mode, quiet-hours, and privacy-preview settings.
- Private JPEG upload, owner gallery/preview, and visible queue/delivery state.
- Safe DOM text rendering; untrusted message content is inserted as text, not HTML.
- Responsive layout and accessible labels/basic status announcements.

## Authentication

The current dashboard login uses the Worker-owned single-owner username/password flow. The password is stored as a PBKDF2-SHA-256 verifier in D1 (310,000 iterations by default); successful login creates a random 12-hour session token, stores only its SHA-256 hash, and sends the token in a `Secure`, `HttpOnly`, `SameSite=Strict` cookie. Owner bootstrap still verifies Cloudflare Access identity plus the one-time bootstrap secret. The Worker separately authenticates device API/WebSocket requests using each device's individual bearer credential.

Do not describe Cloudflare Access as the active dashboard login path; Access is used for the bootstrap identity verification path.

## Remaining limitations

- The dashboard includes a logout control that revokes the owner session and clears the local UI state.
- Dashboard photo upload, private ImageKit storage, queue state, and preview do not mean the photo reaches the physical screen. ESP32 command parsing, authenticated transfer integration, SD gallery browsing/rendering, and media ACKs remain incomplete.
- No privacy PIN enrollment UI or OTA management UI yet. Lighting and Device Health controls are present, but require live Cloud/device acceptance tests.
- Privacy PIN enrollment and verifier are not implemented; the dashboard does not collect or store a PIN.
- Device online status is based on live WebSocket count plus last-seen telemetry; it is not a full hardware health signal.
- Live browser acceptance against the configured Worker, D1 database, owner session flow, and private ImageKit credentials remains a release gate. Cloudflare Access is used for owner bootstrap identity verification, not normal dashboard sign-in.

## Local checks

Run JavaScript syntax validation:

```powershell
node --check .\web-app\public\app.js
```

Cloud Worker tests include a dashboard asset smoke test. Full end-to-end verification still requires configured Worker secrets, D1 migrations, private ImageKit credentials, owner bootstrap/password initialization, a provisioned physical device, and the completed secure firmware runtime.
