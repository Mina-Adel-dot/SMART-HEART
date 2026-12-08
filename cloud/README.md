# Cloud Service

**Status:** BLOCKED — hosting/runtime architecture decision is not yet approved.

Responsibilities:
- Device enrollment and identity.
- Authenticated command delivery and acknowledgements.
- Durable message storage and delivery state.
- Latest mood and pulse desired state.
- Device presence and status.
- Media metadata and short-lived scoped download URLs.

Security requirements:
- No admin/service-role credentials in firmware or browser bundles.
- Device identity must be independently revocable.
- Authorize each device only for its own command/event namespace.
- Validate all incoming payloads against protocol schemas and enforce rate/size limits.

Implementation begins after the cloud architecture ADR is approved. Do not introduce provider-specific assumptions into protocol schemas.
