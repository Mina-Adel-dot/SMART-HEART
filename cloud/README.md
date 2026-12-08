# Cloud Service

**Status:** Architecture selected for MVP; implementation is in progress.

## Approved runtime

See [ADR-001: Cloud Runtime and Realtime Transport](../docs/architecture/ADR-001-CLOUD-RUNTIME.md).

- Cloudflare Workers: HTTPS API and authorization boundary.
- Durable Objects with SQLite: per-device coordination and durable control state.
- WebSockets: realtime control events and acknowledgements.
- Cloudflare R2: media objects; never send media binaries over the control channel.

## Responsibilities

- Device enrollment and independently revocable identity.
- Authenticated command creation and acknowledgement handling.
- Durable message storage and delivery state.
- Latest mood and pulse desired state.
- Device presence and status.
- Media metadata and short-lived scoped download authorization.

## Security requirements

- Browser authentication and device authentication are separate.
- No admin/service-role credentials in firmware or browser bundles.
- Authorize the user for the selected device before accepting a command.
- Authorize each device only for its own DeviceRoom and event namespace.
- Validate incoming payloads against protocol schemas and enforce rate/size limits.
- Never log credentials, private URLs, or message content.

## Implementation order

1. Worker project and local development configuration.
2. DeviceRoom Durable Object with SQLite schema and idempotent command/ACK lifecycle.
3. HTTPS API for health, message creation, message listing, and device status.
4. WebSocket session handling, reconnect behavior, and simulator integration.
5. Browser/device authentication and device provisioning.
6. Mood/pulse desired-state synchronization.
7. R2 media upload/download with bounded device-side transfer.

**Readiness:** Architecture decision is accepted. No cloud runtime, authentication flow, or media transfer is considered verified until implemented and tested. ESP32 WSS/TLS behavior remains **HARDWARE PENDING**.
