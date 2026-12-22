# SMART HEART Image Delivery — End-to-End Engineering Design

**Status:** Implementation plan / contract. This document does not claim that image upload, cloud storage, device transfer, or display rendering is implemented.

## Product behavior

An owner selects a photo from a phone browser. The dashboard uploads it to private object storage and displays it in the device's Memory Timeline. The same photo is queued for the paired ESP32. The device downloads it over authenticated TLS, verifies byte count and SHA-256, stores it on the microSD card using a temporary file and atomic rename, then renders it on the 240×320 ILI9341 display. The dashboard only reports **displayed** after the device sends a matching durable acknowledgement.

## Format and resource limits

- Owner-side input may be JPEG, PNG, HEIC/HEIF, or another browser-supported photo format. The browser normalizes it to JPEG using canvas before upload, avoiding PNG/HEIC decoder requirements on the ESP32.
- Cloud/device payload: image/jpeg only, maximum 10 MiB, dimensions no greater than 4096×4096. Client normalization must cap final encoded size and reject unsupported or oversized results.
- Device display: 240×320. Rendering must use a streaming/file-backed JPEG decoder; never allocate a full decoded RGB565 frame. Fit/crop policy must be deterministic and documented in firmware.
- The microSD card is the persistent image store. The existing LittleFS message archive remains separate. No automatic SD formatting is permitted.
- Every object is addressed by an opaque UUID, never by an owner-supplied path or filename.

## Trust boundaries

1. **Browser → Worker:** existing owner session, same-origin enforcement, device ownership check, CSRF/origin policy, strict request size and MIME/signature checks.
2. **Worker → R2:** private bucket binding only. No public bucket URL, public object ACL, or permanent unauthenticated download URL.
3. **Device → Worker:** existing per-device bearer credential over CA-verified TLS. Device download endpoint must authorize the exact device and media record.
4. **Worker → DeviceRoom:** internal worker-authenticated command. DeviceRoom must not accept browser-supplied object keys or arbitrary download URLs.
5. **Device storage/display:** verify length and SHA-256 before promotion to the final filename. A partial or corrupt transfer must never replace a previously valid image.

## API contract (proposed)

### Owner endpoints

- POST /api/v1/devices/{deviceId}/media — authenticated multipart upload. Accept exactly one normalized JPEG and bounded metadata. The Worker validates owner/device relationship, MIME, JPEG signature, size, and dimensions where safely available; calculates SHA-256 server-side; writes to R2; then inserts the D1 metadata record. If metadata write fails after object creation, delete the newly written object as compensation.
- GET /api/v1/devices/{deviceId}/media — return metadata only, newest first; no object keys or long-lived public URLs.
- DELETE /api/v1/devices/{deviceId}/media/{mediaId} — owner-authorized deletion; reject deletion while a transfer is in a nonterminal state unless cancellation is explicit. Delete R2 object and metadata with recoverable ordering.

### Device endpoints

- GET /api/devices/{deviceId}/media/{mediaId}/content — require existing device bearer authentication. Confirm the media record belongs to the path device and is not deleted; stream the private R2 object with image/jpeg, Content-Length, digest metadata, and Cache-Control: no-store. No redirect to a public URL.
- Device status acknowledgements are sent over the authenticated device WebSocket using versioned frames. Each frame binds eventId, deviceId, mediaId, and sha256; duplicate acknowledgements are idempotent.

## Event and lifecycle

The owner upload creates a media record and a durable delivery event. The Worker sends a compact WebSocket notification containing only identifiers, digest, size, and schema version; image bytes are fetched separately over authenticated HTTPS.

Lifecycle states:

- uploaded: R2 object and D1 metadata are committed.
- queued: delivery event is durably recorded for the device.
- downloading: device has started transfer.
- stored: device verified SHA-256 and atomically promoted the SD file.
- displayed: device rendered the image and acknowledged it.
- failed: terminal or retry-exhausted failure with a bounded reason code.
- deleted: owner requested deletion and cloud object/metadata are removed.

A WebSocket send is not delivery. A successful HTTP download is not display. The UI must never infer displayed from socket connectivity or upload success.

## Firmware transfer and recovery

- Process one image at a time; enforce an explicit queue and maximum pending count.
- Download in bounded chunks to an SD temporary path such as /media/.{mediaId}.part.
- Enforce expected length while streaming; abort if bytes exceed the manifest or the connection is truncated.
- Calculate SHA-256 incrementally while writing. Compare against the trusted manifest before finalization.
- Flush/close, then rename the temporary file to its final opaque media filename. Do not overwrite a valid file until verification succeeds.
- On boot, remove only stale .part files after a conservative age check; preserve all finalized files.
- Persist transfer state so reconnect/reboot can resume safely. Initial implementation may restart a transfer from byte zero; HTTP Range resume is a later optimization.
- Acknowledge stored only after verified SD promotion; acknowledge displayed only after the display renderer reports successful frame completion.
- Use JPEGDEC (or an equivalent file-backed decoder) and bounded MCU/tile buffers. Do not load the full image or a full RGB565 framebuffer into heap.

## Dashboard behavior

- Add a mobile-friendly photo picker, preview, remove-before-upload control, and upload progress.
- Render photo cards in the same Memory Timeline as messages with timestamp and honest lifecycle status.
- Keep images private: load through an authenticated same-origin media endpoint or a short-lived owner-authorized response; do not expose R2 object keys.
- Use textContent/DOM APIs for metadata. Never inject user-controlled filenames as HTML.
- Support keyboard and screen-reader labels; disable duplicate submission while an upload is active.
- Reconcile status after reconnect and page refresh from persisted server state.

## Storage model (proposed)

D1 device_media table fields: media_id UUID primary key, device_id foreign key, owner_id, opaque object_key unique, mime_type, size_bytes, width, height, sha256, created_at, state, last_error_code, stored_at, displayed_at, and deleted_at. Add indexes on (device_id, created_at) and (device_id, state). Object keys must be generated by the Worker and must not contain filenames or personal data.

## Deployment requirements

- Create a **private** R2 bucket in the user's Cloudflare account and bind it as MEDIA_BUCKET. The repository must not contain account IDs, access keys, credentials, or public bucket URLs.
- Apply the D1 migration only after reviewing the target database ID and deployment environment.
- Keep the existing no-cloud/no-network firmware gate in place until protected device credential provisioning, CA-verified TLS, and the media download client are complete and tested.
- Do not deploy or mutate Cloudflare resources automatically as part of code review.
- Free-tier limits must be checked before real use; no paid service is assumed.

## Acceptance gates

1. Unit tests for JPEG normalization limits, MIME/signature rejection, size boundaries, metadata validation, digest mismatch, duplicate IDs, and lifecycle transitions.
2. Worker tests for owner isolation, device isolation, unauthorized download, cross-origin upload rejection, object cleanup on D1 failure, missing object, and no-store private responses.
3. Durable event tests for retry, duplicate event, reconnect replay, and out-of-order acknowledgements.
4. Dashboard mobile tests for camera/gallery selection, progress, failed retry, reload reconciliation, and accessible controls.
5. Firmware native tests for bounded chunk handling, length mismatch, digest mismatch, interrupted transfer, atomic promotion, queue idempotency, and storage-full behavior.
6. Physical hardware tests on the exact ESP32-2432S024R: SD coexistence, file-backed JPEG rendering, portrait/landscape fit, power-loss recovery, repeated transfers, and heap stability.
7. Production gate remains closed until secure provisioning and all tests pass. Final display-enabled firmware upload remains the last board upload in the release sequence.

## Explicit non-goals

- No public image URLs.
- No image encryption claim unless at-rest encryption is implemented and verified.
- No arbitrary image formats on the ESP32.
- No automatic SD format, partition change, eFuse operation, flash encryption, or Secure Boot change.
- No claim of successful display until the device reports a verified displayed acknowledgement.
