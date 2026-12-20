# Device Simulator

**Status:** NOT STARTED.

The simulator will emulate the device-side protocol and state machine without pretending to emulate electrical behavior.

Minimum capabilities:
- Connect using the same logical device identity model as firmware.
- Receive message, mood, pulse, and media-manifest commands.
- Validate protocol version and required fields.
- Deduplicate repeated event IDs.
- Emit accepted/applied/rejected acknowledgements.
- Report online status and simulated capabilities.
- Exercise disconnect/reconnect and retry scenarios.

Simulator test results can establish SOFTWARE VERIFIED for protocol and cloud flows, but never prove display, touch, SD, GPIO, power, or LED electrical behavior.
