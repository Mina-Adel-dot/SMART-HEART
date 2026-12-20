# SMART HEART — Display Adapter Contract

The firmware UI is split into a hardware-independent renderer and a board-specific display adapter.

## Core boundary

- `DeviceUiRenderer` composes Home, Inbox, Quick Actions, Lighting, and More.
- `UiSnapshot` is a read-only, non-owning view of current application state. Text spans must remain valid for the duration of one render call.
- `IDisplaySurface` exposes only frame lifecycle, rectangle fill, and text drawing. A TFT adapter translates these calls to the selected display library.
- The core assumes a 320×240 landscape logical viewport and does not select a controller, SPI bus, GPIO assignment, font implementation, or framebuffer strategy.

## Adapter requirements

1. Implement `IDisplaySurface` with the confirmed display controller and board revision.
2. Configure landscape rotation and report/verify a 320×240 logical viewport.
3. Clip all drawing to the logical viewport.
4. Treat `TextSpan` as UTF-8 bytes; the adapter must define its supported glyph set and avoid reading beyond `length`.
5. Keep drawing non-blocking and avoid full-screen framebuffer allocation.
6. Keep touch calibration and coordinate transformation in a separate adapter; display rotation and touch mapping must be verified together.

## Safety and product behavior

- No credentials, message storage, networking, or business logic belong in the renderer.
- No on-device free-text keyboard is provided.
- The renderer displays only data supplied in `UiSnapshot`; callers must supply validated and appropriately bounded text.
- A display failure must not affect message persistence or outbound quick-action durability.

## Native verification

Run the standard native CMake/CTest suite. `device_ui_renderer_test` uses a fake display surface and exercises all screen compositions without ESP32 hardware.

## Touch coordinate core

The platform-independent `TouchCoordinateMapper` accepts raw controller coordinates plus explicit calibration bounds and display rotation. It maps valid samples into the fixed 320×240 logical landscape viewport. Calibration must be measured on the actual board; the core intentionally provides no guessed raw limits. Samples outside the calibrated bounds and invalid calibration ranges are rejected. The physical XPT2046 adapter remains responsible for sampling, pressure/contact detection, debounce, and supplying verified calibration values.
