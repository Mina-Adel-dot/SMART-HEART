# Web Companion

**Status:** NOT STARTED.

Planned capabilities:
- Secure sign-in and device pairing.
- Send durable text messages.
- Change mood and heart pulse settings.
- Upload supported images and view media sync state.
- View device online/offline status and last-seen time.
- Display message delivery/read acknowledgements.

Security requirements:
- Never expose server-only secrets in client-side code.
- Validate file type and size before upload; validate again server-side.
- Use short-lived scoped media URLs.
- Handle pending, delivered, read, failed, and offline states explicitly.

The UI framework and hosting target will be selected after the cloud architecture decision.
