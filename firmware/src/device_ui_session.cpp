#include "smart_heart/device_ui_session.hpp"

namespace smart_heart {
namespace ui {

DeviceUiSession::DeviceUiSession(std::uint32_t touchDebounceMs)
    : touchNavigation_(touchDebounceMs),
      lastLogicalPoint_{0, 0},
      pendingQuickAction_(QuickActionItem::None),
      pendingGalleryOpen_(false),
      pendingGalleryDelta_(0) {}

bool DeviceUiSession::updateTouch(bool pressed, const RawTouchPoint& raw,
                                  const TouchCalibration& calibration,
                                  std::uint32_t nowMs) {
    if (!pressed) {
        return touchNavigation_.update(false, lastLogicalPoint_, nowMs,
                                       navigation_);
    }

    Point mapped{};
    if (!touchMapper_.map(raw, calibration, mapped)) {
        // An invalid sample cancels a pending press rather than allowing a
        // stale coordinate to trigger navigation after the debounce interval.
        return touchNavigation_.update(false, lastLogicalPoint_, nowMs,
                                       navigation_);
    }

    lastLogicalPoint_ = mapped;
    const bool wasPressed = touchNavigation_.isPressed();
    bool screenChanged = touchNavigation_.update(
        true, mapped, nowMs, navigation_);
    if (!wasPressed && touchNavigation_.isPressed()) {
        if (navigation_.currentScreen() == Screen::More &&
            mapped.y >= 50 && mapped.y < 184 &&
            mapped.x >= 16 && mapped.x < 304) {
            screenChanged = navigation_.openGallery() || screenChanged;
            pendingGalleryOpen_ = true;
        } else if (navigation_.currentScreen() == Screen::Gallery &&
                   mapped.y >= 48 && mapped.y < 184) {
            if (mapped.x < 140) pendingGalleryDelta_ = -1;
            else if (mapped.x >= 180) pendingGalleryDelta_ = 1;
        } else if (navigation_.currentScreen() == Screen::QuickActions) {
            const QuickActionItem action = hitTestQuickAction(makeScreenLayout(), mapped);
            if (action != QuickActionItem::None) pendingQuickAction_ = action;
        }
    }
    return screenChanged;
}

void DeviceUiSession::render(const core::MessageArchive& archive,
                             const core::LightingConfig& lighting,
                             bool connected, TextSpan clockText,
                             IDisplaySurface& display,
                             std::uint16_t galleryCount,
                             std::uint16_t galleryIndex) const {
    UiSnapshot snapshot = viewModel_.build(
        archive, lighting, connected, clockText);
    snapshot.galleryCount = galleryCount;
    snapshot.galleryIndex = galleryIndex;
    renderer_.render(navigation_, snapshot, display);
}

QuickActionItem DeviceUiSession::takeQuickAction() {
    const QuickActionItem action = pendingQuickAction_;
    pendingQuickAction_ = QuickActionItem::None;
    return action;
}

bool DeviceUiSession::takeGalleryOpenRequest() {
    const bool requested = pendingGalleryOpen_;
    pendingGalleryOpen_ = false;
    return requested;
}

std::int8_t DeviceUiSession::takeGalleryDelta() {
    const std::int8_t delta = pendingGalleryDelta_;
    pendingGalleryDelta_ = 0;
    return delta;
}

NavigationState& DeviceUiSession::navigation() {
    return navigation_;
}

const NavigationState& DeviceUiSession::navigation() const {
    return navigation_;
}

}  // namespace ui
}  // namespace smart_heart
