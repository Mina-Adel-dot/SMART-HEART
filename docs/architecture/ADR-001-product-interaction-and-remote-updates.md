# ADR-001: Product Interaction, Two-Way Messaging, and Remote Updates

- **Status:** Accepted product decision
- **Date:** 2026-12-19

## Context

The device uses a small touchscreen and has no external/environmental sensors. Free-text typing on the device would be uncomfortable. The owner must still be able to communicate in both directions and manage the device while physically away.

## Decisions

1. Device-to-owner communication uses fixed predefined messages and touchscreen quick actions; no on-device text keyboard.
2. Owner-to-device free-text messages are composed through the web/mobile dashboard.
3. Two-way communication is a core product capability, not an optional add-on.
4. Ambient Mode and Quiet Hours are manual/time/schedule-driven, never sensor-driven.
5. Device Health Center reports software/device telemetry only, not environmental sensor readings.
6. Remote configuration/content management is supported independently from firmware reflashing.
7. Firmware OTA is a planned capability and must include cryptographic authenticity, integrity verification, safe installation, health confirmation, and rollback/recovery.
8. SD card is the planned persistent local archive; NVS/LittleFS holds settings and recovery metadata.
9. Single-owner architecture remains mandatory.

## Consequences

- Cloud protocol must support device-originated `quick_action` events in addition to owner-originated message commands and acknowledgements.
- Quick-action identifiers and their fixed text catalog must be versioned and validated server-side.
- The dashboard needs owner message composition, catalog management, remote settings, and OTA status surfaces.
- Device UI needs large touch targets, category navigation, send confirmation/status, and offline queue feedback.
- These are approved requirements; none should be marked implemented without code and test evidence.
