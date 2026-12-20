# ADR-002: Owner Identity and Single-Owner Device Binding

- **Status:** Accepted implementation direction
- **Date:** 2026-12-19

## Decision

SMART HEART uses Cloudflare Access with Email OTP as the owner identity provider for the first production release. The Cloudflare Worker independently verifies the signed Access JWT using the team's published JWKS; it never trusts an email header supplied by a browser or a frontend-only route guard.

The Worker checks the verified email against the singleton owner row in D1. The first owner is initialized once through a bootstrap endpoint protected by both a valid Access identity and a one-time high-entropy bootstrap secret. Cloudflare Access policy must allow only the intended owner email.

Each device receives a separate high-entropy credential. Only its SHA-256 digest is stored in D1. Device credentials are not shared across a fleet, never appear in URLs, and are not exposed to browser code. The owner can access only devices whose D1 owner binding matches the verified Access email. Device authentication is independent and restricted to the matching device ID.

## Runtime configuration

Required Worker bindings/secrets:
- D1 binding: `DB`
- `ACCESS_TEAM_DOMAIN`: the Cloudflare Access team domain (for example `team.cloudflareaccess.com`)
- `ACCESS_AUD`: the exact audience tag of the Access application
- `OWNER_BOOTSTRAP_SECRET`: random, high-entropy secret used once to initialize the owner

Cloudflare Access application:
1. Create path-scoped applications protecting `/`, `/api/v1/*`, and `/ws/owner/*` on the Worker hostname.
2. Enable Email OTP as the login method.
3. Add a narrowly scoped Allow policy for the single intended owner email.
4. Put the exact Audience (AUD) tags for all three owner-facing applications into `ACCESS_AUD` as a comma-separated list.
5. Do not protect `/api/devices/*` or `/ws/device/*` with interactive Access. Device requests must reach the Worker directly so its individual bearer-credential check can run; those paths are not anonymous because the Worker enforces device authentication.

## Bootstrap and provisioning

1. Sign in through the Cloudflare Access email OTP flow.
2. Call `POST /api/v1/auth/bootstrap` with the Access JWT supplied by Cloudflare and `X-Owner-Bootstrap-Secret`.
3. The Worker creates the singleton owner row only if none exists. A second attempt is rejected.
4. Call `POST /api/v1/devices` with `{ "displayName": "SMART HEART" }`.
5. The Worker returns a device ID and its credential once. Store the credential securely in the device's provisioning process; never paste it into source control or a public dashboard.

## Security behavior

- Access JWT validation checks RS256 signature, key ID, issuer, audience, expiry, not-before, and issued-at bounds.
- Owner identity is derived only from the verified JWT email and compared with D1.
- A device bearer credential is hashed before D1 lookup; revoked credentials stop working.
- WebSocket role is derived from the verified owner or device credential. A query parameter cannot select a role.
- Owner routes verify device ownership before accessing the DeviceRoom.
- Old shared `API_TOKEN` and `DEVICE_TOKEN` authentication is removed from the production API path.

## Release gate

This code is not production-ready until the D1 migration is applied to the intended Cloudflare database, Access is configured with the correct team domain/AUD and owner allowlist, secrets are set outside Git, and live tests confirm valid-owner, wrong-owner, invalid-token, revoked-device, and reconnect flows. No credentials belong in repository files.


## WebSocket path separation

- Owner dashboard: `/ws/owner/devices/{deviceId}` — protected by Cloudflare Access; the Worker validates the Access JWT and D1 ownership.
- ESP32/simulator: `/ws/device/devices/{deviceId}` — excluded from the Access login gate; the Worker validates the individual device bearer credential and limits it to that device.

This separation is mandatory. Putting the device WebSocket behind the interactive Email OTP application would prevent an unattended ESP32 from reaching the Worker.
