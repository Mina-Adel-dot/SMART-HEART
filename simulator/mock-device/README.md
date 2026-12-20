# SMART HEART Mock Device

A lightweight Node.js simulator for the Cloud Worker message/ACK and device-originated quick-action protocol.

## Requirements

- Node.js 20+
- SMART HEART Cloud Worker running locally
- A provisioned device ID and its individual device credential

## Local Worker setup

PowerShell terminal 1 — from `cloud/worker`:

```powershell
npm ci
Copy-Item .dev.vars.example .dev.vars
# Configure ACCESS_TEAM_DOMAIN, ACCESS_AUD, and OWNER_BOOTSTRAP_SECRET.
npm run dev
```

The local Access JWT test harness is used by automated tests. For an interactive local owner session, configure a Cloudflare Access application for the Worker hostname and use its Email OTP flow. Apply the D1 migration before bootstrapping.

## Provision the owner and device

After signing in through Cloudflare Access, initialize the owner once using the Access JWT and bootstrap secret:

```http
POST /api/v1/auth/bootstrap
Cf-Access-Jwt-Assertion: <Cloudflare Access JWT>
X-Owner-Bootstrap-Secret: <one-time bootstrap secret>
```

Then create a device from the authenticated owner session:

```http
POST /api/v1/devices
Cf-Access-Jwt-Assertion: <Cloudflare Access JWT>
Content-Type: application/json

{ "displayName": "SMART HEART" }
```

Save the returned `device.id` and `credential` securely. The raw credential is returned only once; D1 stores only its SHA-256 hash. Do not commit it or place it in a URL.

## Run the simulator

PowerShell terminal 2 — from `simulator/mock-device`:

```powershell
npm ci
$env:DEVICE_ID = "<provisioned-device-id>"
$env:DEVICE_TOKEN = "<one-time-device-credential>"
$env:CLOUD_WS_URL = "ws://127.0.0.1:8787"
# Optional fixed touchscreen action simulation:
$env:QUICK_ACTION_ID = "miss_you"
npm start
```

The device connects to `/ws/device/devices/{deviceId}`. Exclude this device path from Cloudflare Access enforcement; the Worker still requires and validates the individual device bearer credential. Owner WebSockets use `/ws/owner/devices/{deviceId}` and are protected by Cloudflare Access.

## Send an owner message

From an authenticated same-origin owner session:

```http
POST /api/v1/devices/{deviceId}/messages
Cf-Access-Jwt-Assertion: <Cloudflare Access JWT>
Idempotency-Key: <new UUID>
Content-Type: application/json

{ "sender": "Owner", "content": "Every message brings you closer." }
```

The owner identity is verified by the Worker from the Cloudflare Access JWT and matched against the D1 owner/device binding. The browser must never receive a device credential.

## Expected behavior

1. The Worker validates owner identity and device ownership.
2. The Worker persists the message before realtime delivery.
3. The mock device receives and validates the command.
4. The mock device sends an ACK using the original `eventId`.
5. The owner-side DeviceRoom receives the acknowledgement event.
6. If `QUICK_ACTION_ID` is set, the simulator sends one fixed catalog action with a stable event ID and retries after reconnect until Cloud acceptance.

The simulator's duplicate set and pending quick action are process-local only. They are not substitutes for firmware-persistent retry storage, SD archive behavior, hardware bring-up, or end-to-end physical verification.
