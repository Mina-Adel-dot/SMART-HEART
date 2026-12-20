# ESP32 Firmware

**Status:** PlatformIO baseline builds successfully. Hardware integration remains pending physical board verification.

Target: ESP32-2432S024R CYD, **landscape 320×240 logical display**, no external PSRAM.

## Current implementation

- Generic ESP32 compile baseline using the `esp32dev` PlatformIO profile.
- Serial boot confirmation at 115200 baud.
- Hardware-independent message domain model and protocol-v1 validation.
- Bounded in-memory message archive with duplicate detection and delivery/read state transitions.
- Platform-independent binary message codec (SHM1) with strict bounds, validation, and corruption/truncation rejection.
- Platform-independent archive snapshot codec (SHAR) with record framing, CRC32 integrity checks, and restore validation.
- Bounded outbound quick-action queue with atomic storage persistence, stable event IDs, catalog-v1 validation, CRC32-protected snapshots, and protocol-v1 JSON frame encoding.
- Transport-independent quick-action outbox that retains events until authenticated Cloud acceptance is validated.
- Hardware-independent UI-to-outbox bridge that maps the five typed touch actions to the exact Cloud catalog-v1 IDs and persists them before reporting success; event UUID, device ID and UTC timestamp remain supplied by the trusted runtime.
- Validated device connection configuration: hostname, device ID, 64-character Cloud-issued device token, TLS CA certificate and fixed device WebSocket path.
- ESP32 WebSocket transport adapter using WebSockets 2.4.1, bearer authorization headers, CA-verified WSS, heartbeat and reconnect interval. It is not yet wired into the runtime composition root.
- Inbound owner-message handler that validates protocol-v1 messages and sends `accepted` only after an injected store confirms durable, idempotent persistence. Failed persistence deliberately produces no ACK so Cloud replay remains enabled.
- Two-slot LittleFS archive adapter with generation counters, per-slot CRC32, staged write/read-back verification, fallback to the newest valid slot, and no format-on-mount-failure behavior.
- Main boot path mounts LittleFS without formatting and restores the persistent message archive; this is pre-SD storage, not a substitute for the planned SD archive.
- Native tests for connection configuration and persistence-before-ACK behavior.
- Hardware-independent RGB lighting effects and 8-bit PWM level conversion.
- Hardware-independent lighting controller with non-blocking time-based updates.
- Main runtime starts a RubyRed breathing effect and reports calculated RGB levels once per second over Serial.
- Native C++ tests for message validation, message and archive encoding/decoding, lighting behavior, controller timing, quick-action queue/outbox, and connection configuration.

## Integration status

The transport adapter is a compile-time integration slice, not a connected product yet. Wi-Fi provisioning, secure credential storage, CA trust provisioning, authenticated acceptance-frame parsing, and runtime composition remain outstanding. The inbound handler is a tested core seam only; it is not yet connected to the persistent archive in the network runtime. LittleFS provides a pre-SD persistent archive with two-slot recovery, but its power-loss behavior still requires physical-board validation. No credentials or production host are embedded in the repository. The adapter fails closed unless a valid host, Cloud-issued device token and trusted CA PEM are supplied.

## Device UI core (implemented; hardware adapter pending)

- Platform-independent landscape layout model for the 320×240 logical viewport.
- 32 px header, bounded content region, and 48 px bottom navigation.
- Navigation hit-testing uses half-open rectangles to prevent adjacent buttons from both accepting an edge tap.
- Four navigation targets (Inbox, Quick Actions, Lighting, More) each meet the 36 px minimum touch-target rule.
- Platform-independent navigation state tracks the active screen and selected navigation item, with safe no-op behavior for invalid/repeated selections and a Home return action.
- Native tests cover layout geometry, touch targets, hit-testing, navigation transitions, active-tab state, and Home return behavior.
- Added a hardware-independent screen renderer and display-surface interface for Home, Inbox, Quick Actions, Lighting, and More. The renderer uses bounded 320×240 geometry and fixed-size view data; no framebuffer or hardware-specific library is required.
- Native fake-display tests cover frame lifecycle and each screen composition, including brightness clamping.
- The platform-independent `DeviceUiSession` now composes calibrated raw-touch mapping, debounced navigation, view-model snapshot generation, and renderer calls behind hardware-neutral interfaces.
- The Inbox view model exposes the three most recent messages (newest first), sender, date, unread state, and bounded UTF-8-safe previews; full detail selection and paging remain pending.
- Native integration tests exercise the software composition path. The TFT driver, physical XPT2046 sampling/calibration, and `main.cpp` runtime wiring are still not complete.

## Planned modules

- runtime lifecycle and diagnostics
- SD-backed archive adapter and recovery tests (the current runtime uses LittleFS as pre-SD persistent storage; SD remains deferred to the final phase)
- RGB hardware output adapter with non-blocking animation
- Wi-Fi provisioning and reconnect manager
- authenticated Cloud acceptance-frame validation and command acknowledgement integration
- concrete landscape display driver and partial-render adapter over the hardware-independent renderer
- concrete XPT2046 sampling/pressure adapter, physical calibration workflow, and runtime wiring
- HOME / INBOX / QUICK ACTIONS / LIGHTING / TIMELINE screens
- bounded media downloader and SD archive
- watchdog strategy and OTA update path

## Engineering rules

- Device UI is landscape-first; baseline logical viewport is 320×240. Verify actual display rotation and touch mapping together on the physical board.
- Keep UI, animation, and network operations non-blocking.
- Keep hardware behind interfaces so business logic can be host-tested.
- Avoid full-screen framebuffer assumptions.
- Do not freeze GPIO assignments until the exact CYD revision and exposed pins are physically checked.
- Do not enable RGB GPIO output until the LED driver circuit and pin assignments are verified.
- Never log credentials, access tokens, or private URLs.
- Never use insecure TLS or disable certificate verification.
- Physical behavior remains **HARDWARE PENDING** until tested on the actual board.

See [Device Landscape UI Specification](../docs/ui/DEVICE-LANDSCAPE-UI.md) for the screen layout and interaction rules.

## Run native core tests

From this directory, with CMake and a C++ compiler installed:

```powershell
cmake -S .\tests -B .\tests\build
cmake --build .\tests\build
ctest --test-dir .\tests\build --output-on-failure
```

## Device configuration and NVS

The transport-independent `DeviceConfigurationManager` validates schema-v1 settings, enforces monotonically increasing versions, and commits a candidate through `IDeviceConfigurationStorage` before updating its in-memory state. The ESP32 adapter stores the non-secret configuration as one fixed-size, versioned, CRC-checked NVS blob through Preferences. Corrupt data is reported as recovery-required and is not silently replaced.

The protocol dispatcher accepts `command.config`, rejects unknown or malformed fields, applies the configuration through the manager, and sends `config.ack` only after durable NVS storage succeeds. Duplicate versions are acknowledged idempotently; stale versions are ignored; failed storage is reported as rejected. The main boot path loads persisted settings and applies the lighting preview configuration.

The NVS record contains lighting, ambient/quiet-hours, and privacy flags only. It does not contain the device bearer credential, Wi-Fi password, Privacy PIN, or PIN verifier. The SD-card message archive remains a separate final implementation phase and is not replaced by this settings adapter.

## Quick-action outbox persistence

The bounded quick-action retry queue uses its own Preferences/NVS blob and is restored at boot. The queue payload already includes format versioning and CRC validation; the NVS adapter enforces the 8 KiB bound, checks write length, and reads back the committed bytes. A corrupt queue is reported and preserved rather than automatically cleared. This NVS blob is only for the small retry queue, not the long-term message archive; the latter remains reserved for the SD-card phase.

## Touch coordinate core

- Added a platform-independent touch coordinate mapper for the fixed 320×240 landscape UI.
- Added a debounced touch-navigation controller that emits one action per stable press, ignores contact bounce and held-finger repeats, and handles `millis()` rollover safely.
- Navigation state now accepts logical touch points and routes bottom-navigation taps through the same half-open hit regions used by the layout tests.
- The Quick Actions screen renders all five predefined actions from Cloud catalog v1 using a compact three-row landscape grid; labels are kept aligned with the server catalog.
- Mapping requires explicit raw X/Y calibration bounds measured on the physical panel; no assumed calibration or GPIO defaults are embedded.
- Supports 0°, 90°, 180°, and 270° coordinate transforms and rejects invalid calibration or out-of-range raw samples.
- Native tests cover all four rotations, corner mapping, invalid ranges, and out-of-calibration samples.
- This is a tested coordinate core only. XPT2046 sampling, calibration workflow, debounce, gesture recognition, and runtime wiring remain hardware integration work.
