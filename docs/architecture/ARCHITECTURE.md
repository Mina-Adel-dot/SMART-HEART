# SMART HEART — System Architecture

## 1. Product boundaries

SMART HEART is a single-owner connected companion. The owner uses a web/mobile dashboard for comfortable free-text composition and remote administration. The device uses its small touchscreen for reading, selecting predefined quick actions, reactions, and local controls.

No external/environmental sensors are in scope. Ambient behavior is driven by user settings and time schedules only.

The physical ESP32-2432S024R touchscreen is installed in **landscape (horizontal) orientation**. Device UI implementation must use a landscape-first layout; do not design the device screens as portrait.

## 2. Logical components

```text
Owner Web / Mobile Dashboard
  |  HTTPS: owner commands, configuration, catalog management
  |  WebSocket: live status and message events
  v
Cloud Worker / API
  |-- Owner authentication and authorization
  |-- Single-owner device binding
  |-- Message validation, persistence, idempotency
  |-- Quick-action catalog validation
  |-- Device command routing and acknowledgements
  |-- Configuration versioning and update metadata
  |-- OTA manifest / signed artifact metadata
  v
Device Durable Room / Message Store
  |  authenticated WebSocket session
  v
ESP32 Application
  |-- Network / reconnect / sync manager
  |-- Message service and bounded queues
  |-- Quick-action selector (fixed catalog only)
  |-- Inbox / timeline / reactions
  |-- Display and touch manager
  |-- Lighting engine and scheduler
  |-- Privacy manager
  |-- Health monitor
  |-- Storage manager
  v
Landscape Touchscreen + RGB output + SD card + NVS/LittleFS
```

## 3. Communication directions

### Owner to device

1. Owner composes a message in the dashboard.
2. Cloud authenticates the owner and validates the target device.
3. Cloud persists the command with a unique event/message ID and idempotency key.
4. Cloud delivers it to the device WebSocket when online.
5. Device validates and stores the message locally, then sends `accepted` / `applied` acknowledgement.
6. Cloud updates delivery state and notifies the dashboard.

### Device to owner

1. Owner-defined, versioned quick-action catalog is synchronized to the device.
2. User taps a large fixed action on the touchscreen.
3. Device sends `quickActionId`, stable event ID, device ID, timestamp, and catalog version. It does not send arbitrary user-entered text.
4. Cloud authenticates the device connection and validates the action ID against the active catalog.
5. Cloud resolves the approved fixed text, persists a device-originated message, and notifies the owner dashboard.
6. Retries with the same event ID are deduplicated.

Device-originated events such as a deliberate Time Capsule completion or a user-confirmed action may also create a notification, but only through explicitly defined event rules. Do not generate arbitrary unsolicited messages.

## 4. Storage responsibilities

| Storage | Data |
|---|---|
| SD card | Intended final long-term message archive, timeline records, archive indexes, and future bounded attachments (final phase; hardware not yet installed/verified) |
| LittleFS | Pre-SD persistent message archive using two alternating CRC-checked slots and recovery fallback |
| NVS | Device settings, calibration/configuration metadata, active catalog version, and recovery/update metadata |
| RAM | Bounded queues, current UI state, transient message processing |
| Cloud database / Durable Object storage | Authoritative synchronized messages, owner/device events, idempotency records, acknowledgements, configuration versions, update status |

Writes to the SD archive must be recoverable and validated. A failed sync must not delete the local copy. The SD adapter must tolerate missing/corrupt media and report health status. SD support is planned until the card is physically installed and tested.

## 5. Remote management and OTA

Remote configuration/content updates are separate from firmware updates. Configuration updates are schema-versioned, authenticated, validated, and applied atomically where possible.

Firmware OTA must use authenticated manifests, cryptographic image authenticity verification, integrity checks, compatible board/partition checks, safe staging, post-boot confirmation, and rollback/recovery. Do not install while power is unsafe. Report current/target version and update state to the dashboard. Offline devices check for pending updates after reconnecting.

## 6. Security invariants

- Single-owner authorization for dashboard and device operations.
- Device credentials are unique and never exposed to the dashboard/browser.
- No secrets in source control or logs.
- Validate every message, quick action, config document, and update manifest.
- Use stable IDs and idempotency to make retries safe.
- Secret-message PIN is not encryption; encryption requires a separate reviewed key-management design.
- OTA artifacts must be authenticated, not merely downloaded over HTTPS.

## 7. Hardware/software boundary

The firmware boot path now initializes NVS-backed configuration/outbox state and mounts the two-slot LittleFS message archive without formatting on failure. It still does not initialize the display, touch controller, RGB hardware, SD card, Wi-Fi, or cloud transport. Keep these adapters behind interfaces and do not freeze pin mappings without checking the exact CYD revision. Physical behavior remains HARDWARE PENDING until tested on the actual board.

## 8. Device UI orientation

The device display is landscape. See [Device Landscape UI Specification](../ui/DEVICE-LANDSCAPE-UI.md) for layout rules. All new device UI work must follow that specification; dashboard responsive breakpoints are separate from the physical display orientation.
