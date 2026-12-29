# ADR-001: Cloud Runtime and Realtime Transport

- **Status:** Accepted for MVP
- **Date:** 2026-12-08
- **Decision owners:** SMART HEART project
- **Scope:** MVP cloud control plane and media storage

## Context

SMART HEART needs a small cloud service that can:
- accept user-authored messages from a web application;
- persist commands before delivery;
- deliver commands and state changes to one ESP32 device in near real time;
- record device acknowledgements and presence;
- retain the latest mood and pulse desired state;
- store media outside the realtime control channel and provide bounded authenticated downloads.

The device has constrained RAM and no external PSRAM. The protocol must remain transport-neutral so that provider changes do not require redesigning firmware payloads.

## Decision

Use the following Cloudflare services for the MVP:

1. **Cloudflare Workers** — HTTPS API, request validation, authorization boundary, and routing.
2. **Cloudflare Durable Objects with SQLite storage** — one logical DeviceRoom per device, coordinating browser/device realtime sessions and owning per-device command state, acknowledgements, desired mood/pulse state, and presence.
3. **WebSockets** — bidirectional control events and acknowledgements. Connections must reconnect and restore state after interruption.
4. **ImageKit private media storage** — JPEG object storage and CDN delivery. The Worker uploads with its server-only private API key and marks each asset private. Owner previews and device downloads use short-lived signed URLs after Worker authorization. Media bytes never travel through WebSocket messages; the control channel carries metadata and short-lived transfer instructions only.

The application will use HTTPS for durable command creation and retrieval. WebSockets provide low-latency notification and acknowledgement; they are not the only source of truth. A command is persisted before delivery is attempted.


## Implementation status note — 29 December 2026

Implementation uses ImageKit for both existing and new private media. The Worker validates JPEG type, dimensions, size, and SHA-256, uploads with `isPrivateFile=true`, and stores the returned ImageKit file path plus metadata in D1. Owner previews and per-device downloads are proxied by the Worker through five-minute signed URLs. No R2 bucket, subscription, or binding is part of the approved architecture.

The dashboard currently uses the Worker-owned owner username/password session flow for normal sign-in. Cloudflare Access identity verification is used by the owner bootstrap endpoint; it is not the active dashboard login flow.

## Logical request flow

1. An authenticated web client submits a message to the Worker over HTTPS.
2. The Worker validates the request and resolves the authorized device.
3. The device's Durable Object creates a durable command with a stable eventId and messageId.
4. If the device is connected, the command is sent over its WebSocket. Otherwise it remains pending.
5. The device validates and applies the command, persists its local state, and sends an ACK with the original eventId.
6. The Durable Object validates the ACK and updates delivery state. The web client receives the state change over its own WebSocket or by querying the HTTPS API.
7. On reconnect, the device receives pending commands and the latest desired mood/pulse state.

## Data ownership

- **Durable Object SQLite:** device-scoped message/command records, ACK state, latest desired mood/pulse state, and last reported status.
- **ImageKit:** private media objects only; metadata and authorization remain in the control plane.
- **Web application:** presentation and user session; no device master secret or Cloudflare credentials.
- **Firmware:** device-scoped credential and bounded local archive; no Cloudflare account secrets.

## Security requirements (implementation gates)

- Browser authentication and device authentication are separate.
- Every device has an independently revocable identity/credential; no shared fleet-wide secret.
- The Worker authorizes the user to control the selected device before forwarding commands.
- The device may only join its own DeviceRoom and submit its own status/ACK events.
- Credentials are stored as deployment secrets or secure device configuration, never committed to Git.
- Validate schemas, enforce payload bounds and rate limits, and avoid logging message contents or credentials.
- Media downloads use short-lived, scoped authorization and verify length plus SHA-256 on-device.

**Important:** This ADR selects the runtime and transport; it does not claim that authentication, authorization, provisioning, or media transfer have already been implemented. Those remain required engineering work before production use.

## Free-tier and cost guardrails

The current Cloudflare documentation lists a Workers Free allowance of 100,000 requests/day. Durable Objects have separate free-plan request, duration, and SQLite storage limits; the free plan uses SQLite-backed Durable Objects. ImageKit usage is subject to the selected plan's storage, bandwidth, and transformation quotas.

Provider quotas and pricing can change; check current ImageKit plan limits and usage before public launch. Do not describe the service as unconditionally free.

## Consequences

### Positive
- One platform provides HTTPS APIs, realtime coordination, and object storage.
- Durable Objects provide a single coordination point for each device.
- SQLite-backed per-device state is sufficient for the single-device MVP and can be load-tested before expanding.
- Media is isolated from the constrained realtime control channel.
- The protocol remains independent of Cloudflare-specific implementation details.

### Trade-offs
- The project adopts Cloudflare-specific runtime code in the cloud layer.
- WebSocket reconnection, duplicate delivery, and ACK idempotency must be implemented explicitly.
- Browser identity and device provisioning need a deliberate design; neither is solved by selecting the platform.
- ESP32 TLS/WebSocket behavior must be verified on the actual ordered board.

## Alternatives considered

- **Managed MQTT broker:** natural fit for embedded messaging, but adds a broker/provider and separate media/API services. MQTT remains a possible future transport adapter.
- **Firebase:** integrated realtime and storage options, but the current protocol and media transfer requirements still need careful vendor-specific mapping.
- **Supabase:** attractive relational data and storage integration, but adds a separate realtime connection model and does not remove the need for device identity and bounded media transfer.
- **Custom always-on server:** more operational responsibility than needed for the MVP.

## Validation required

- Unit tests for command creation, duplicate ACK handling, pending delivery, and reconnect replay.
- Contract tests against Protocol v1 JSON Schemas.
- Integration test: web client -> Worker -> DeviceRoom -> simulator -> ACK -> web client.
- Load and cost checks for expected message frequency and WebSocket connection duration.
- Hardware verification of ESP32 WSS reconnect and TLS memory use when the board arrives.

## References

- Cloudflare Workers pricing: https://developers.cloudflare.com/workers/platform/pricing/
- Cloudflare Workers limits: https://developers.cloudflare.com/workers/platform/limits/
- Durable Objects pricing: https://developers.cloudflare.com/durable-objects/platform/pricing/
- Durable Objects limits: https://developers.cloudflare.com/durable-objects/platform/limits/
- Durable Objects WebSockets: https://developers.cloudflare.com/durable-objects/best-practices/websockets/
- ImageKit pricing: https://imagekit.io/plans/
