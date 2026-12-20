# SMART HEART Owner Dashboard

**Status:** First owner-dashboard slice implemented on the connected-memory feature branch. This is not the complete product UI or a production release.

## Deployment model

The dashboard is served as static assets by the same Cloudflare Worker origin. This keeps browser API and WebSocket requests same-origin and avoids exposing device credentials in browser code.

Static files:
- `public/index.html`
- `public/styles.css`
- `public/app.js`

The Worker asset binding points to `web-app/public`. The dashboard uses no client-side framework or runtime package dependencies in this first slice.

## Implemented in this slice

- Owner session check through `GET /api/v1/auth/me`.
- Device list and selection.
- Owner-to-device text message composer.
- Message history and delivery/ACK display.
- Owner WebSocket for acknowledgement and device quick-action events.
- Device provisioning with one-time credential display.
- Device credential rotation with one-time display.
- Responsive layout and accessible labels/basic status announcements.
- Safe DOM text rendering for message content; untrusted message text is never interpolated into HTML.

## Authentication

Cloudflare Access protects the dashboard root path, owner API paths, and owner WebSocket path using path-scoped applications with the same single-owner Email OTP policy. Their exact AUD values are configured as a comma-separated `ACCESS_AUD` Worker setting.

The device API and device WebSocket paths must not be placed behind interactive Email OTP. They are protected by the Worker using the individual device bearer credential.

## Current limitations

- No logout control yet; Access session lifecycle is managed by Cloudflare Access.
- No media upload or attachments.
- No advanced Inbox filters/search, media attachments, dedicated Custom Lighting Studio, device health center, privacy PIN enrollment UI, or OTA UI yet.\n- Privacy PIN remains local to the device; the dashboard does not collect or store the PIN.
- The dashboard does not persist or cache device credentials. A provisioning/rotation credential is displayed once for secure manual device provisioning.
- Device online status is based on last-seen telemetry, not a live sensor.\n- Cloud and dashboard features have automated Worker tests, but live browser acceptance against configured Cloudflare Access and a remote D1 database remains a release gate.
- Browser UI acceptance and end-to-end tests against a deployed Access/D1 environment remain required.

## Local and CI checks

Run JavaScript syntax check:

```powershell
node --check .\web-app\public\app.js
```

Worker tests include a same-origin dashboard asset smoke test. Full end-to-end verification requires Cloudflare Access and D1 configuration.
