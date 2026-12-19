# SMART HEART Mock Device

A lightweight Node.js simulator for the first cloud message/ACK integration test.

## Requirements

- Node.js 20+
- SMART HEART Cloud Worker running locally
- The same local `DEVICE_TOKEN` configured in the Worker

## Run

PowerShell terminal 1 — start the Worker from `cloud/worker`:

```powershell
npm install
Copy-Item .dev.vars.example .dev.vars
# Edit .dev.vars and set API_TOKEN and DEVICE_TOKEN to long random values.
npm run dev
```

PowerShell terminal 2 — start the mock device from `simulator/mock-device`:

```powershell
npm install
$env:DEVICE_ID = "demo-heart"
$env:DEVICE_TOKEN = "the-same-device-token-from-cloud-worker-dev-vars"
# Optional: simulate a touchscreen quick action (use one catalog ID).
$env:QUICK_ACTION_ID = "miss_you"
npm start
```

PowerShell terminal 3 — send a message:

```powershell
$env:API_TOKEN = "the-api-token-from-cloud-worker-dev-vars"
$headers = @{ Authorization = "Bearer $env:API_TOKEN"; "Idempotency-Key" = [guid]::NewGuid().ToString() }
$body = @{ sender = "Web App"; content = "Every message brings you closer." } | ConvertTo-Json
Invoke-RestMethod -Method Post -Uri http://localhost:8787/api/devices/demo-heart/messages -Headers $headers -ContentType "application/json" -Body $body
```

The mock device can optionally send one protocol-v1 quick action by setting `QUICK_ACTION_ID` to a server catalog ID (`thinking_of_you`, `miss_you`, `thank_you`, `good_night`, or `send_message`). It generates one stable event ID and retries it after reconnect until Cloud acknowledges it. This is process-local simulation only; production firmware must persist the outbound event before sending.

Expected behavior:
1. The API responds with the persisted command and `queued: true`.
2. The mock device prints the message.
3. The mock device sends an ACK using the original `eventId`.
4. The cloud updates the command acknowledgement state.

The simulator keeps a process-local duplicate set only. It is not a substitute for the firmware's persistent deduplication, local archive, or hardware validation.
