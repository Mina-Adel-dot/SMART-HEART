# SMART HEART — Device Landscape UI Specification

**Target hardware:** ESP32-2432S024R HW-950 / CYD, 2.4-inch touchscreen  
**Orientation:** Landscape (horizontal), mandatory  
**Baseline logical viewport:** 320 × 240 pixels (verify actual driver rotation and touch mapping on the physical board before release)

## 1. Core rules

- Build every on-device screen for landscape first. Do not rotate the product UI into a portrait composition.
- Use a compact, high-contrast interface with large touch targets and short labels.
- Keep primary navigation and the most important action visible without scrolling where practical.
- Do not provide an on-device text keyboard or free-text input. The owner composes arbitrary text in the web/mobile dashboard.
- Device-to-owner communication uses fixed, owner-approved quick-action buttons.
- Touch coordinates must be calibrated for the actual display rotation. Display rotation and touch-coordinate transformation must agree.
- Avoid relying on environmental sensors; none are installed or in scope.
- Keep UI rendering independent from storage, networking, and message business logic.

## 2. Screen layout patterns

### Home

- Landscape header: time/status and connection indicator.
- Main area: latest message or a concise welcome/ambient presentation.
- Bottom navigation: Inbox, Quick Actions, Lighting, and More.
- Show offline/sync state without hiding locally archived messages.

### Interactive Inbox

- Use a compact list with message preview, sender, and time.
- The current UI core provides a three-message recent preview (newest first) with unread indicators and bounded UTF-8-safe text spans. Full selection, detail view, and paging are still pending.
- The platform-independent `DeviceUiSession` composes calibrated touch mapping, contact debouncing, navigation, view-model generation, and display rendering. It does not replace the physical display/touch adapters.
- Reserve a readable message-detail area for the selected message.
- Provide clear unread/read state and safe navigation back to the list.
- Message content must be rendered as text, not interpreted as markup.

### Memory Timeline

- Use a horizontally efficient chronological list or grouped timeline.
- Keep date separators compact and support paging/virtualized loading from local archive.
- Show local/cloud sync state without treating a failed sync as deletion.

### Quick Actions

- Present a small grid of large fixed action tiles.
- Never ask the user to type on the device.
- Display only the active, validated catalog version.
- Persist an outbound event before attempting network delivery; retry with the same event ID until Cloud acceptance is acknowledged.

### Lighting Studio

- Use a landscape color/preset workspace with clearly separated preset selection and effect controls.
- Provide a preview and an explicit apply/save action.
- Store validated settings locally and synchronize versioned configuration separately from firmware OTA.

### More / Device Health / Privacy / Ambient

- Group less-frequent controls into concise landscape panels.
- Device Health reports software and device telemetry only: connectivity, firmware, uptime, heap, SD status, sync state, and errors.
- Privacy PIN controls must not be described as encryption.
- Ambient Mode and Quiet Hours are manual/time/schedule driven, never sensor driven.

## 3. Interaction and accessibility

- Prefer touch targets of at least 36 × 36 logical pixels where the screen permits; prioritize reliable taps over dense controls.
- Keep important controls away from screen edges and avoid overlapping touch regions.
- Provide visible pressed/selected/disabled states.
- Use consistent back/home navigation and avoid deep navigation stacks.
- Do not depend on color alone to communicate status.
- Keep text concise and test legibility at the actual physical viewing distance.

## 4. Engineering acceptance checks

- [ ] Display driver initializes in landscape and reports the expected logical dimensions.
- [ ] Touch calibration maps all four physical corners to the matching UI corners.
- [ ] No portrait-only layout or portrait coordinate assumptions remain.
- [ ] Quick-action tiles are touchable without accidental adjacent activation.
- [ ] Inbox and timeline remain usable with long message lists.
- [ ] UI remains responsive during network loss and SD-card errors.
- [ ] No on-device free-text keyboard exists.
- [ ] Test screenshots and touch results are recorded from the actual board before release.

## 5. Hardware caution

The baseline 320 × 240 viewport is the expected landscape geometry for this display class, but the final rotation constant, driver dimensions, touch transform, and touch calibration must be confirmed together on the physical board. Do not infer touch orientation from display orientation alone.
