# SMART HEART — A Connected Memory

A rechargeable, two-way connected desk companion combining a touchscreen interface, ambient heart lighting, and a synchronized personal media/message archive.

## Project objective

Complete and verify the software before the ordered hardware arrives. Hardware arrival should be used for board-specific bring-up, wiring, integration, and physical validation—not to begin core software development.

## Current project status

- Repository foundation: in progress
- Cloud architecture: decision pending
- Web companion app: not started
- ESP32 firmware: starter baseline exists in prior project work; migration/refactor and test coverage pending
- Media synchronization: design pending
- Hardware integration: pending physical delivery

## Readiness labels

Use these labels consistently:

- **SOFTWARE VERIFIED** — implemented and validated by repeatable unit, simulator, or integration tests.
- **HARDWARE PENDING** — software is ready, but the relevant behavior requires the actual board or physical circuit to validate.
- **BLOCKED** — an unresolved prerequisite prevents reliable implementation or verification.

Code being written is not, by itself, evidence that a subsystem is complete. Completion requires requirements, implementation, tests and results, documentation, a commit, and integration with dependent modules.

## Hardware baseline

The current ordered hardware baseline is the **V3 CYD-based design** recorded in the latest project decisions. Do not silently substitute the older ESP32 DevKit V1 concept.

Board-specific details that still require physical verification must be marked **[VERIFY ON HARDWARE]**, including the exact display controller, touch variant/calibration, SD behavior, exposed GPIO availability, and actual power/thermal behavior.

The uploaded SMART_HEART_Project_Spec.md.txt is Revision 1.0 and describes an earlier preliminary ESP32 DevKit V1 / ST7789 / potentiometer concept. Keep it as historical reference until it is reconciled with the current V3 ordered hardware baseline; do not use its pin map as the current wiring specification.

## Software delivery sequence

1. Repository, requirements, protocol schemas, architecture decision records, and CI foundation.
2. Cloud service: device identity, authentication, message/state synchronization, acknowledgements, presence, and media metadata.
3. Web companion: messaging, mood/pulse controls, media upload, and device status.
4. ESP32 firmware: display/UI, touch input, lighting control, networking, local storage, reconnect behavior, and OTA strategy.
5. Media pipeline: upload processing, bounded/chunked device downloads, SD storage, and archive rendering.
6. Simulator, automated contract/integration tests, observability, security review, and release-candidate checklist.

## Proposed repository layout

    SMART-HEART/
    ├── firmware/
    ├── cloud/
    ├── web-app/
    ├── protocol/
    ├── simulator/
    ├── docs/
    │   ├── architecture/
    │   ├── hardware/
    │   ├── firmware/
    │   └── cloud/
    └── .github/
        └── workflows/

Create subsystem files as their requirements and interfaces are agreed. Avoid placeholder code that appears production-ready.

## Engineering constraints

- Keep media transfer separate from real-time control events; do not send image/video payloads through the real-time messaging channel.
- Design for bounded RAM use on the ESP32; avoid assuming a full-screen framebuffer or external PSRAM.
- Support offline behavior and reconnect-safe synchronization.
- Never commit passwords, private keys, service-role keys, or device secrets.
- Keep unresolved board-specific assumptions explicit and testable.
- Prefer small, reviewable commits and automated checks.

## First milestone: foundation

- [ ] Reconcile current V3 hardware baseline with the historical Revision 1.0 concept document.
- [ ] Select and document the cloud architecture in an ADR.
- [ ] Define versioned JSON event schemas and message acknowledgement rules.
- [ ] Add CI checks for protocol validation, web tests, cloud tests, and firmware static/build checks where feasible.
- [ ] Define simulator contracts before depending on physical hardware.
