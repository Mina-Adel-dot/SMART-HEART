# SMART HEART – Device Photo Delivery

## Current implementation

- The owner dashboard accepts a phone photo, normalizes it to JPEG, and uploads it through the authenticated Worker API.
- ImageKit stores each uploaded JPEG as a private file. D1 stores its ImageKit file path, integrity metadata, and lifecycle state.
- Worker upload attempts to enqueue a command.media message into the device's Durable Object.
- Durable Object persists commands, sends to connected device sockets, and replays pending commands after reconnect.
- Device media.ack frames are validated and lifecycle transitions are persisted and broadcast to the dashboard.
- Firmware now contains a bounded streaming SD media writer. It accepts a UUID media ID, exact byte count, and expected SHA-256; writes in chunks no larger than 4 KiB to a .part file; verifies the streaming digest and a second read-back digest; and only then renames to .jpg.

## Firmware integration still pending

The Worker streams the private ImageKit asset only after device bearer authentication; the SD writer is deliberately not mounted or called from main.cpp yet. A separate transfer coordinator now validates the command identity and canonical relative path, reuses an already verified image on command replay, uses the provisioned root CA and bearer credential for HTTPS, disables redirects, requires HTTP 200 plus exact Content-Length and image/jpeg, streams in 2 KiB chunks into the SD writer, and renders the committed file through the JPEG display method. It does not start Wi-Fi and is not yet called by main.cpp. The production runtime must first complete:

1. Protected credential provisioning and fail-closed network readiness.
2. A bounded command.media parser in DeviceProtocolDispatcher.
3. Connect the transfer coordinator to a bounded command parser and a durable ACK outbox. The coordinator already rejects redirects, wrong content length, non-JPEG responses, and digest mismatch.
4. Integration with the already-mounted SD filesystem without mounting/formatting twice or disrupting the archive storage SPI bus.
5. Verify the TJpg_Decoder output byte order, baseline/non-progressive JPEG behavior, tile clipping, and memory use on the exact 4 MB/no-PSRAM board.
6. A durable media ACK outbox so downloading, stored, displayed, and failed events survive reconnects.
7. Physical validation of SD/display coexistence, interrupted transfer recovery, corrupt image rejection, and sustained rendering.

## Safety/release gate

Do not enable Wi-Fi/WebSocket startup, mount the SD writer in the app, or upload firmware as part of this change. No flash erase, format, partition change, Secure Boot, eFuse, or flash-encryption action is authorized. The final display firmware upload remains the last board operation after software and physical release gates pass.
