# SMART HEART Owner Dashboard

**Status:** Functional first product slice; not yet the complete product UI or a production release.

## Deployment model

The dashboard is served as static assets by the same Cloudflare Worker origin. Browser API and WebSocket requests remain same-origin, and device credentials are never stored in browser code.

Static files:
- `public/index.html`
- `public/styles.css`
- `public/app.js`

The Worker asset binding points to `web-app/public`. The dashboard has no client-side framework or runtime package dependencies.

## Implemented

- Owner session validation through `GET /api/v1/auth/me`.
- Device listing, selection, provisioning, and one-time credential rotation display.
- Owner-to-device free-text message composer, message history, and delivery/ACK status.
- Live owner WebSocket for message acknowledgements, device quick actions, and configuration acknowledgements.
- Inbox message timeline grouped by local calendar day.
- Message reactions: heart, love, hug, kiss, and sparkles; selecting the active reaction removes it.
- Time Capsules with future unlock times; sealed content is not returned by the list API until unlocked.
- Versioned remote lighting, ambient mode, quiet-hours, and privacy-preview settings.
- Safe DOM text rendering; untrusted message content is inserted as text, not HTML.
- Responsive layout and accessible labels/basic status announcements.

## Authentication

Cloudflare Access protects the dashboard root path, owner API paths, and owner WebSocket path using path-scoped applications with the same single-owner Email OTP policy. Their exact AUD values are configured as a comma-separated `ACCESS_AUD` Worker setting.

The device API and device WebSocket paths must not be placed behind interactive Access login. They are protected by the Worker using each device's individual bearer credential.

## Remaining limitations

- No logout control yet; Access session lifecycle is managed by Cloudflare Access.
- No advanced Inbox search/filtering or media attachments.
- No dedicated Custom Lighting Studio, Device Health Center, privacy PIN enrollment UI, or OTA management UI yet.
- Privacy PIN enrollment remains local to the device; the dashboard does not collect or store the PIN.
- Device online status is based on last-seen telemetry, not a live hardware health signal.
- Live browser acceptance against configured Cloudflare Access and a remote D1 database remains a release gate.

## Local checks

Run JavaScript syntax validation:

```powershell
node --check .\web-app\public\app.js
```

Cloud Worker tests include a dashboard asset smoke test. Full end-to-end verification still requires configured Cloudflare Access, D1, and a provisioned physical device.