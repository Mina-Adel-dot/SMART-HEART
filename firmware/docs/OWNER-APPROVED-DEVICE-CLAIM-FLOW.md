# Owner-Approved Device Claim Flow

**Decision:** Adopt an owner-confirmed pending-claim workflow for first-time device pairing.
**Status:** Architecture decision; implementation must follow this contract. No production rollout is authorized.

## Why this is the selected approach

The existing 15-minute setup code is a bearer capability. It must not directly create a device or return a long-lived credential. A pending request separates possession of the code from authorization to activate a device. The owner approves only after independently confirming a short comparison phrase with the intended recipient through a separate private channel.

This preserves a phone-only setup experience. The recipient does not need an account, computer, or technical configuration beyond joining the device setup Wi-Fi and entering the one-time code.

## Security boundary and honest claim

This flow is **owner-authorized**, not cryptographic proof that a request came from a particular ESP32. A stolen setup code can still create a pending request. A malicious requester can choose or receive a comparison phrase. The owner must compare the phrase with the intended recipient over an independent channel before approving.

Do not claim device attestation, physical proximity, or device identity binding. A caller-provided nonce, public key, MAC address, AP SSID, or HTTP header does not establish those properties.

## Protocol

### 1. Issue a claim

The authenticated owner creates a claim from the dashboard.

- Generate 20 uppercase hexadecimal characters (80 bits of entropy).
- Store only SHA-256(code), with a 15-minute expiry.
- Display the code once; never log it or put it in URLs.
- Dashboard copy must say: "Share privately. Do not post or forward to anyone else."

### 2. Start a pending request

The phone setup page submits the code over HTTPS to the Worker.

```http
POST /api/v1/device-claims/request
Content-Type: application/json

{"setupCode":"ABCD-EF01-2345-6789-ABCD"}
```

The Worker validates the code and creates a pending request, but:
- Does not create a device row.
- Does not mark the claim redeemed.
- Does not issue a device credential.
- Does not accept Wi-Fi credentials at this stage.

The Worker returns:
- An opaque request ID.
- A random 256-bit poll token (shown only once; store only its hash).
- A short random comparison phrase, preferably a word pair from a curated unambiguous list (not a 4–6 digit numeric OTP).
- A short expiry, no later than the underlying claim expiry.

The device setup page displays the comparison phrase and explains: "Tell the owner this phrase. Wait for approval."

The poll token remains only in the device's volatile memory and must never be exposed to browser JavaScript, logs, URLs, or analytics. Because the current portal is served by the ESP32 itself, implementation must ensure the token is not accidentally persisted or copied into page assets.

### 3. Owner reviews and confirms

The authenticated dashboard lists pending requests with:
- Device display name.
- Comparison phrase.
- Request creation and expiry times.
- Status: waiting, approved, rejected, expired.

The dashboard must not auto-approve. The owner contacts the intended recipient through a separate private channel and asks them to read the phrase shown on the device setup page. The owner approves only if it matches exactly and the owner initiated this setup for this recipient.

A matching phrase is a human cross-check, not a cryptographic device identity proof. UI wording must not overstate it.

### 4. Approve or reject

```http
POST /api/v1/device-claims/{requestId}/approve
```

Only the authenticated owner who owns the underlying claim may approve. Approval is a one-way state transition from pending to approved, is conditional on both request and claim being unexpired, and is idempotent only for the same already-approved request.

```http
POST /api/v1/device-claims/{requestId}/reject
```

Rejection invalidates the pending request and its poll token. The setup code must not be silently redeemed by rejection. Owner may issue a new claim after reviewing the event.

### 5. Device polls and receives credential

```http
POST /api/v1/device-claims/poll
Content-Type: application/json

{"requestId":"...","pollToken":"..."}
```

- Pending: return only `{"status":"pending"}`.
- Rejected or expired: return a terminal status without secrets.
- Approved: atomically consume the claim, create the device row and credential hash, and return the credential once.
- Replayed poll after successful issuance: return a terminal `already_completed` response, never the credential again.

If the device loses power or the response is lost after issuance, do not recover or re-display the plaintext credential. The owner revokes the orphaned device if one exists and issues a fresh claim. A later protocol may add a carefully designed retry-safe delivery envelope, but it must not store the plaintext credential in D1.

The device must use verified TLS, trusted time, and a protected credential store before it polls for approval or requests finalization. The present firmware does not yet meet this end-to-end condition.

## State machine

```text
issued
  ├── expired
  └── pending
       ├── rejected
       ├── expired
       └── approved
            ├── expired (if claim expiry passed before finalization)
            └── completed (device row + credential hash committed)
```

Only one active pending request may exist per setup code. Starting a second request must fail with a conflict or invalidate the previous pending request through an explicit, audited replacement flow. Never permit parallel requests to race for the same claim.

## Data model requirements

Use a dedicated pending-request table rather than overloading `redeemed_at`:

- `id`: random opaque identifier, primary key.
- `code_hash`: reference to the setup claim, unique while active.
- `poll_token_hash`: SHA-256 of a random 256-bit token.
- `confirmation_phrase`: temporary phrase shown to the owner; delete on terminal transition.
- `status`: constrained enum-like text (pending/approved/rejected/completed/expired).
- `created_at`, `expires_at`, `approved_at`, `completed_at`.
- No plaintext setup code, poll token, Wi-Fi password, or device credential.

Store the comparison phrase only while the request is pending; it is not an authenticator. Apply database constraints and conditional updates so transitions are atomic.

## Abuse controls

- Keep per-IP attempt limits, and add per-claim pending-request limits.
- Bound request bodies and validate exact JSON keys.
- Never put secrets in query parameters.
- Use `Cache-Control: no-store` for all claim endpoints.
- Require same-origin and authenticated owner session for list/approve/reject.
- Add audit metadata without storing raw IP addresses or secrets.
- Expire pending rows and poll tokens; clean up old terminal rows on a bounded retention schedule.
- Return generic invalid/expired errors to unauthenticated callers.
- Do not let request creation extend the claim expiry.

## Required tests

Worker:
- Unauthenticated owner list/approve/reject denied.
- Invalid, expired, malformed, and already-used codes rejected.
- Starting a request creates no device and no credential.
- Only one active request per claim.
- Poll token stored only as a hash; wrong token rejected.
- Owner can approve only own claim.
- Approval after expiry rejected.
- Rejection invalidates poll token.
- Pending poll returns no credential.
- Approved poll creates exactly one device and credential hash.
- Concurrent poll calls result in one issuance only.
- Replay never returns plaintext credential.
- Rate limits and request-size limits work.
- No secret appears in logs or response errors.

Firmware:
- Comparison phrase rendered and copied exactly.
- Poll token held only in volatile memory.
- TLS validation and trusted-time failure prevent polling.
- Protected store readiness is verified before final poll.
- Credential write/readback failure fails closed.
- Power loss and malformed response never cause plaintext credential logging.
- Secret buffers are zeroized after success/failure.

Dashboard:
- Pending list is owner-scoped.
- No approve button is enabled until owner acknowledges independent phrase verification.
- Approval and rejection require explicit confirmation.
- Expiry and terminal states refresh correctly.
- Do not expose poll tokens or setup-code hashes.

## Release gates

1. Implement and test the Worker migration/API first.
2. Implement owner dashboard review/approve/reject UI.
3. Implement device-side request and polling over verified TLS.
4. Complete protected NVS / Flash Encryption release lifecycle and verify it on the actual board.
5. Only then allow the portal to collect Wi-Fi credentials and persist them.
6. Review all changes and obtain explicit owner approval before production D1 migration or Worker deployment.

No eFuse, Flash Encryption, Secure Boot, partition, SD/archive, or production Cloudflare action is part of this decision record.
