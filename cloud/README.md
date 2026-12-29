# Cloud Service

**Status:** Core Worker source is implemented and CI-tested; live deployment and hardware integration remain incomplete.

## Approved runtime

See [ADR-001: Cloud Runtime and Realtime Transport](../docs/architecture/ADR-001-CLOUD-RUNTIME.md).

- Cloudflare Workers: HTTPS API and authorization boundary.
- Durable Objects with SQLite: per-device coordination and durable control state.
- WebSockets: realtime control events and acknowledgements.
- Current implementation: ImageKit private files with D1 metadata and Worker-authorized streaming. The Worker uploads JPEGs server-side using its private API key, marks every upload private, and serves short-lived signed reads after owner/device authorization. Never expose the ImageKit private key or send media binaries over the control channel.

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
7. Private ImageKit media upload/download with bounded device-side transfer and short-lived signed URLs.

**Readiness:** Worker source and automated tests cover owner/device authorization, messaging, configuration, media metadata/queueing, and Durable Object WebSockets. New media uploads and reads use private ImageKit files; no R2 account, bucket, or binding is required. The ImageKit private key must be configured as a Worker secret. Worker/D1 deployment, owner bootstrap and password-session initialization, and browser acceptance remain pending. Cloudflare Access is used for bootstrap identity verification. Firmware Wi-Fi/WSS startup remains fail-closed pending an approved protected credential store and provisioning/recovery design; physical media download/display/ACK remains incomplete.
