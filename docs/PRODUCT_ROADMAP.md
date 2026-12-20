# SMART HEART — Product Roadmap

**Status:** Approved requirements; implementation and verification tracked separately.  
**Product principle:** A single-owner, touchscreen-first connected memory companion that supports two-way communication and secure remote evolution.

## Hardware constraints

- Target device is the ESP32-2432S024R CYD-class board with a small touchscreen.
- The touchscreen is the only user-facing input/display surface on the device.
- No environmental or external sensors are part of the product. Do not add requirements that depend on ambient light, motion, temperature, proximity, or similar sensor readings.
- Device-originated messages are selected from predefined fixed messages / quick actions. No on-device free-text keyboard.
- Owner-originated messages are composed through the web/mobile dashboard and delivered to the device.
- SD card is planned as persistent local message/archive storage; it is not considered installed or tested until physically fitted.

## Approved features

1. **Interactive Inbox** — view, open, read/unread, favorite, and manage messages on the touchscreen and dashboard.
2. **Memory Timeline** — chronological archive and memory browsing.
3. **Custom Lighting Studio** — configure supported RGB colors, brightness, effects, and presets.
4. **Time Capsule** — schedule messages for a future unlock time; never reveal before the unlock condition is satisfied.
5. **Message Reactions** — reactions associated with messages and synchronized between device and owner dashboard.
6. **Privacy PIN / Secret Messages** — local privacy gate and secret-message visibility controls. Do not claim encryption until a reviewed encryption/key-management design is implemented.
7. **Device Health Center** — software/device telemetry only: connectivity, firmware version, uptime, heap, SD status/capacity, sync state, and subsystem errors. No sensor telemetry.
8. **Ambient Mode + Quiet Hours** — manually or schedule/time controlled; no ambient sensor dependency.
9. **Two-Way Communication** — owner to device through dashboard; device to owner through fixed touchscreen quick actions and approved system events.
10. **Remote Device Management** — change supported configuration and content while away from the device.
11. **Firmware OTA** — securely deliver firmware releases over Wi-Fi, with integrity/authenticity verification and recovery/rollback strategy.

## Two-way message interaction

- Device UI shows large touch targets grouped into simple categories.
- Each quick action maps to a stable `quickActionId`; the device sends the identifier, not arbitrary free text.
- Cloud validates the identifier against the published catalog, persists a message event, and notifies the owner's dashboard.
- Owner messages are created in the dashboard, persisted in cloud storage, and delivered to the device over the authenticated device channel.
- Delivery/receipt/application acknowledgements are separate states. Retries must be idempotent.

## Remote update classes

### Remote configuration/content

Examples: quick-action catalog, lighting presets, quiet-hour schedule, UI configuration, and supported feature settings. These should be versioned, validated, persisted safely, and applied without reflashing firmware where possible.

### Firmware OTA

Requires Wi-Fi/internet, authenticated update metadata, signed firmware or equivalent cryptographic authenticity verification, image integrity checks, compatible hardware/partition checks, safe installation, post-boot health confirmation, and rollback/recovery. An offline device checks for pending updates after reconnecting. Device must remain powered throughout installation.

## Delivery stages

| Stage | Scope | Exit evidence |
|---|---|---|
| 0 | Requirements, architecture, protocol and CI | Reviewed docs, versioned contracts, passing CI |
| 1 | Cloud message contract + device-originated quick actions | Cloud tests for allowlist, persistence, idempotency, delivery and auth |
| 2 | Firmware network client + reconnect/ack queue | Native tests + simulator integration; hardware still pending |
| 3 | Display/touch UI + quick-action catalog | Board-specific display/touch tests |
| 4 | SD adapter + durable archive | Reboot/power-loss persistence tests on actual SD hardware |
| 5 | Inbox, timeline, reactions, lighting and schedules | Feature tests and end-to-end acceptance |
| 6 | Remote configuration + OTA | Signed update, failure recovery and rollback tests |
| 7 | Privacy and health center integration | Security review and regression suite |

## Readiness labels

- **SOFTWARE VERIFIED:** repeatable automated/simulator tests pass.
- **HARDWARE PENDING:** software exists but physical behavior has not been verified on the actual board.
- **BLOCKED:** unresolved prerequisite prevents reliable implementation or verification.
- **PLANNED:** approved requirement not yet implemented.
