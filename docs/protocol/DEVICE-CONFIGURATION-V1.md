# Device Configuration Protocol v1

## Purpose

This protocol delivers owner-managed device preferences independently of firmware OTA. Configuration is persisted by the Cloud Worker before any live delivery attempt. A disconnected device retrieves the latest committed version after reconnecting.

## Owner API

- `GET /api/v1/devices/{deviceId}/config` returns the committed configuration. A device with no saved configuration receives the version-1 defaults at version `0`.
- `PUT /api/v1/devices/{deviceId}/config` requires the owner session and same-origin write policy.
- Request body: `{ "expectedVersion": 0, "config": { ... } }`.
- The update succeeds only if `expectedVersion` matches the current version. Successful writes increment the version exactly once.
- A stale update returns HTTP `409` with `configuration_version_conflict` and the current version.
- The Worker commits the new version to D1 before attempting live WebSocket delivery. If the device is offline, the response is `stored_for_sync`; the saved version remains authoritative.

## Device API and live command

- `GET /api/devices/{deviceId}/config` requires the device bearer credential.
- The Worker may also push `command.config` over the authenticated device WebSocket.
- The command payload contains `schemaVersion`, monotonically increasing `version`, `updatedAt`, and the validated `config` document.
- Devices must ignore older versions, validate the full document before applying it, persist accepted settings locally, and acknowledge only after successful apply. The device acknowledgement is a `config.ack` WebSocket frame with `schemaVersion`, `deviceId`, `version`, `status` (`applied` or `rejected`), `receivedAt`, and an optional bounded `errorCode`. The Worker records the latest acknowledgement and notifies owner WebSocket clients. Device-side validation, local persistence, and acknowledgement generation remain firmware integration requirements until implemented and tested.

## Schema v1

The configuration document has `schemaVersion: 1` and exactly three configuration sections (four top-level keys total):

- `schemaVersion`: integer constant `1`.
- `lighting`: mode, named preset, RGB color, brightness, effect, and effect period.
- `ambient`: enabled state and quiet-hours enabled/start/end.
- `privacy`: whether a local Privacy PIN is enabled and whether secret-message previews are hidden.

Validation rejects unknown keys, unsupported enums, out-of-range values, malformed 24-hour clock values, and documents larger than 8 KiB.

## Security and privacy

- The PIN itself and any PIN verifier are never sent in this document or stored in the Cloud configuration row. `pinEnabled` is only a UI/policy flag; local PIN enrollment and secure verifier storage are separate firmware work.
- Configuration updates are owner-authorized and scoped to the owner's bound device.
- Device reads require that device's credential.
- This protocol is not firmware OTA and cannot authorize executable code.
- The current schema contains no sensor, location, or biometric settings.

## Acceptance evidence

Cloud validation tests cover defaults, schema validation, optimistic concurrency, device authorization, persistence, live push, and applied acknowledgement handling. Firmware-side application and acknowledgement generation remain pending. Firmware validation must separately cover version monotonicity, invalid-document rejection, local persistence, offline catch-up, and applied/failed acknowledgements.
