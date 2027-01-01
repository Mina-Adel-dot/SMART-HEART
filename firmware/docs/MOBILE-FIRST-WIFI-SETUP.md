# Mobile-First Wi-Fi Setup — Proposed Product and Security Design

**Status:** The owner claim-code API/dashboard is merged in `main` but not production-deployed. A firmware SoftAP/captive-portal shell is implemented behind the unprovisioned-device path; it deliberately does not collect Wi-Fi credentials or redeem setup codes until the protected provisioning backend and security lifecycle are ready.

## 1. Product intent

SMART HEART is a remote memory and messaging gift. The owner sends photos and messages from the remote owner dashboard. The recipient should only need the device touchscreen for everyday use and a phone for first-time Wi-Fi setup. She should not need a computer, CLI, USB cable, account, or a separate mobile app.

The device remains online at the recipient's home. Once paired, incoming photos/messages are delivered from the cloud and stored in the local archive. A new item produces a gentle lighting notification (no loud sound or sudden bright flash); the recipient chooses when to open it. She can browse saved memories, reply with a message from the device, and adjust lighting locally.

## 2. Chosen onboarding experience

Use ESP32 SoftAP + a local captive-portal-style setup page as the primary first-time setup path. USB serial is retained only as a developer/service recovery path, not the recipient-facing workflow.

### Recipient flow

1. Power on the device. If no valid protected connection configuration is available, show a friendly **Connect SMART HEART** screen.
2. The device starts a temporary WPA2-protected setup network with a per-session SSID such as `SMART-HEART-AB12` and a cryptographically random, one-time passphrase.
3. Show a QR code that encodes the Wi-Fi join information. Also show the network name, passphrase, and local URL as accessible manual fallbacks. QR rendering is optional until the exact display library and screen layout are verified.
4. The recipient scans the QR code with her phone camera and joins the device's Wi-Fi network. The phone may warn that this network has no internet; the page must clearly tell her to remain connected to SMART HEART.
5. A captive portal may open automatically. Always provide a fallback URL, `http://192.168.4.1`, because captive-portal auto-launch differs across Android/iOS versions and is not guaranteed.
6. The page shows nearby Wi-Fi networks, lets her select one, and asks for its password. Avoid asking her to type SSIDs when a scan result is available; provide a manual SSID option only for hidden networks.
7. The device validates the submitted configuration and attempts to join the selected home Wi-Fi while keeping the local setup page available for status.
8. The recipient enters a short, one-time **device setup code** supplied by the owner (for example, sent in the same chat as the gift instructions). The code is not the long-lived device token. The page must explain this in one simple sentence.
9. Over its verified TLS connection to the canonical Cloudflare Worker, the device redeems the one-time code. The Worker returns the device identity and device credential once; the device holds them only in RAM until the approved protected-store flow commits and verifies the complete connection configuration. The code expires and cannot be reused.
10. Only after home Wi-Fi, owner-authorized device claim, approved channel verification, and protected storage readback succeed does the device stop the setup AP, clear temporary secrets from RAM, and enter normal operation. If any step fails, show a simple retry/support message and preserve the archive.

### Everyday use after setup

- The recipient does not need to keep using the phone or the setup portal.
- The owner sends photos/messages from the existing owner dashboard while living elsewhere.
- The device receives and archives incoming items; a gentle, quiet lighting cue indicates something new.
- The recipient opens items when she chooses, browses old photos/messages, replies from the touchscreen, and changes lighting locally.
- A network outage must not erase queued or archived memories. Reconnect and delivery retry should be automatic.

## 3. SoftAP and portal behavior

- Generate a fresh, unpredictable SSID suffix and WPA2 passphrase for each setup session using the ESP32 hardware random source. Fail closed if the random source is not available.
- Do not use a shared default password, device serial number, MAC address, or predictable derivation as the AP password.
- Limit the setup AP to one associated station where supported. Do not expose the portal on the home Wi-Fi interface.
- Bind the setup HTTP server only to the SoftAP interface and a fixed local address.
- Use captive DNS redirection only while setup mode is active. Do not intercept or proxy general internet traffic.
- Serve a small, self-contained page from firmware; do not load JavaScript, fonts, analytics, or other assets from a public CDN.
- Use clear mobile-first controls, large tap targets, plain language, and no technical jargon.
- Apply request size limits, strict content types, SSID/password length validation, CSRF/session nonce checks, rate limits, and bounded parsing.
- Expire setup sessions automatically (proposed default: 5 minutes, with a visible retry action). A physical on-device action is required to reopen setup after successful provisioning.
- Never print Wi-Fi passwords, pairing secrets, device tokens, or submitted request bodies to serial logs.

## 4. Security model and open decision

The temporary AP's unique high-entropy WPA2 passphrase provides link-layer confidentiality and proof of possession for a physically local setup session. The setup page must be reachable only through that temporary AP, with a one-client limit and a short-lived session nonce.

This is a proposed bootstrap model, not yet an approved replacement for the repository's authenticated-and-confidential provisioning-channel gate. Before any real credential is accepted or persisted, security review must decide whether WPA2 link protection plus the physical QR/passphrase ceremony meets the project's threat model, or whether an additional application-layer authenticated-encryption channel is required.

Do not claim that HTTP by itself is encrypted. Do not assume browser WebCrypto is available on an ordinary `http://192.168.4.1` origin; browsers generally restrict WebCrypto to secure contexts. If application-layer AEAD is required, select and test a browser-compatible, reviewed implementation and a compatible ESP32 implementation rather than inventing cryptography or relying on CDN code.

## 5. Device identity and owner-authorized claim

Wi-Fi credentials alone are not enough for SMART HEART to connect to its cloud account. The firmware also requires a device ID, a 256-bit device token, the canonical Worker host/port, and the pinned root CA. These values must not be typed manually by the recipient.

The current owner dashboard's Add Device flow now issues a separate, short-lived, one-time setup code rather than showing the long-lived device bearer token. The code contains 20 uppercase hexadecimal characters (80 bits of entropy), is displayed in five groups of four, and expires after 15 minutes. The owner shares it privately with the recipient; the device is intended to redeem it directly with the Worker after joining home Wi-Fi. The Worker stores only the SHA-256 hash, caps active owner claims, atomically consumes a code on redemption, and rate-limits attempts by hashed source IP. This API/dashboard change is merged in PR #96, but production deployment and the D1 migration remain gated and have not been performed.

The setup code is a bootstrap claim, not a replacement for the device's long-lived credential. The long-lived 256-bit token is generated during redemption, returned only to the device over its verified TLS connection, and stored as a hash in D1. Firmware-side TLS redemption and protected persistence remain separate implementation work.

## 6. Protected persistence and fail-closed behavior

The current firmware already gates Wi-Fi/WebSocket startup on a valid configuration loaded from the protected connection store. The default `esp32dev` PlatformIO environment does not activate the required encrypted-NVS / Flash Encryption release lifecycle and `nvs_keys` partition, so it must remain fail-closed.

The portal must not:
- write real Wi-Fi credentials to ordinary Preferences/NVS or LittleFS;
- mark the provisioning channel secure merely because the phone joined the AP or because a caller supplied an enum;
- create or activate a device identity/token without the owner-authorized cloud registration flow;
- start normal Wi-Fi/WebSocket messaging before protected storage and lifecycle checks pass;
- format, clear, migrate, or overwrite the SD archive or existing photos.

A successful local Wi-Fi test is not permission to persist credentials. The final flow must validate the candidate configuration, use the approved authenticated channel verifier, write atomically through the protected store, and perform protected readback before reporting durable success.

## 7. UX and recovery requirements

- Setup page title: **Connect SMART HEART**.
- One primary action: **Connect**.
- Use human-readable errors: “Password may be incorrect”, “Could not connect to this Wi-Fi”, “Please move closer to your router”, and “Try again”.
- Never require the recipient to understand 2.4 GHz/5 GHz, IP addresses, DHCP, DNS, or security settings.
- If the phone switches back to mobile data or another Wi-Fi network, show a short instruction to reconnect to SMART HEART SETUP.
- Keep the setup screen visible until the home network is confirmed and the device can proceed to the protected network path.
- A deliberate physical/touch action must be documented for reopening setup or entering recovery; do not expose an unauthenticated remote reset endpoint.
- Preserve the SD archive and LittleFS data across setup retries and credential recovery.

## 8. Implementation phases

1. **Cloud claim-code design:** Add an owner-authorized one-time setup-code lifecycle without exposing the long-lived device token to the recipient. Define expiry, hashing, rate limits, redemption, revocation, and recovery.
2. **Portal UX prototype:** A firmware shell now starts a temporary WPA2 SoftAP when protected credentials are unavailable, limits it to one station, uses a fresh 80-bit random passphrase per boot, and redirects captive-portal probes to a local bilingual status page. The current page intentionally has no Wi-Fi password or claim-code form because protected persistence is not ready. Wi-Fi scan, form submission, claim-code entry, and progress/error states remain pending.
3. **Threat-model review:** Decide whether WPA2 bootstrap is sufficient or whether browser-to-device AEAD is mandatory. Document the decision and tests.
4. **Protocol and parser tests:** Fuzz portal request parsing, enforce limits, test session expiry, retries, disconnects, malformed input, and secret zeroization.
5. **Protected-store integration:** Only after the approved channel verifier and actual board security lifecycle are implemented and reviewed. No irreversible eFuse or partition action is included in this proposal.
6. **Bench acceptance:** Test Android and iOS onboarding, home-router connection, wrong password retry, router unavailable, power loss, reconnect, and archive preservation on the exact board.
7. **End-to-end acceptance:** Claim the device through the owner dashboard, deliver remote messages/photos, verify durable archive and ACK/retry, test device-to-owner replies, and verify gentle lighting notifications.

## 9. Explicit safety boundaries

This implementation does not enable Flash Encryption or Secure Boot, burn eFuses, change partitions, accept or persist real credentials, redeem a setup code from firmware, flash hardware, deploy production services, or alter SD/archive contents. Each such action remains a separate reviewed step with an explicit recovery plan and owner approval where required.
