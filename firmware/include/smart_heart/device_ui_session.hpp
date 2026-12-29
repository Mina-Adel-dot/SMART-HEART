#pragma once

#include "smart_heart/device_ui_renderer.hpp"
#include "smart_heart/touch_coordinate_mapper.hpp"
#include "smart_heart/touch_navigation_controller.hpp"
#include "smart_heart/ui_view_model.hpp"

namespace smart_heart {
namespace ui {

// Platform-independent composition point for the device UI.
// A board adapter supplies calibrated raw touch samples and an IDisplaySurface.
class DeviceUiSession {
public:
    explicit DeviceUiSession(std::uint32_t touchDebounceMs = 30);

    bool updateTouch(bool pressed, const RawTouchPoint& raw,
                     const TouchCalibration& calibration,
                     std::uint32_t nowMs);

    void render(const core::MessageArchive& archive,
                const core::LightingConfig& lighting,
                bool connected, TextSpan clockText,
                IDisplaySurface& display,
                std::uint16_t galleryCount = 0,
                std::uint16_t galleryIndex = 0) const;

    QuickActionItem takeQuickAction();
    bool takeGalleryOpenRequest();
    std::int8_t takeGalleryDelta();

    NavigationState& navigation();
    const NavigationState& navigation() const;

private:
    NavigationState navigation_;
    TouchCoordinateMapper touchMapper_;
    TouchNavigationController touchNavigation_;
    UiViewModel viewModel_;
    DeviceUiRenderer renderer_;
    Point lastLogicalPoint_;
    QuickActionItem pendingQuickAction_;
    bool pendingGalleryOpen_;
    std::int8_t pendingGalleryDelta_;
};

}  // namespace ui
}  // namespace smart_heart
