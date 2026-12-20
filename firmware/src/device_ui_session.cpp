#include "smart_heart/device_ui_session.hpp"

namespace smart_heart {
namespace ui {

DeviceUiSession::DeviceUiSession(std::uint32_t touchDebounceMs)
    : touchNavigation_(touchDebounceMs),
      lastLogicalPoint_{0, 0},
      pendingQuickAction_(QuickActionItem::None) {}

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
    const bool screenChanged = touchNavigation_.update(
        true, mapped, nowMs, navigation_);
    if (!wasPressed && touchNavigation_.isPressed() &&
        navigation_.currentScreen() == Screen::QuickActions) {
        const QuickActionItem action = hitTestQuickAction(makeScreenLayout(), mapped);
        if (action != QuickActionItem::None) pendingQuickAction_ = action;
    }
    return screenChanged;
}

void DeviceUiSession::render(const core::MessageArchive& archive,
                             const core::LightingConfig& lighting,
                             bool connected, TextSpan clockText,
                             IDisplaySurface& display) const {
    const UiSnapshot snapshot = viewModel_.build(
        archive, lighting, connected, clockText);
    renderer_.render(navigation_, snapshot, display);
}

QuickActionItem DeviceUiSession::takeQuickAction() {
    const QuickActionItem action = pendingQuickAction_;
    pendingQuickAction_ = QuickActionItem::None;
    return action;
}

NavigationState& DeviceUiSession::navigation() {
    return navigation_;
}

const NavigationState& DeviceUiSession::navigation() const {
    return navigation_;
}

}  // namespace ui
}  // namespace smart_heart
