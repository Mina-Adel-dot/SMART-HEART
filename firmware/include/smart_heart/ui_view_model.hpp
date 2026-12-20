#pragma once

#include "smart_heart/device_ui_renderer.hpp"
#include "smart_heart/lighting.hpp"
#include "smart_heart/message_archive.hpp"

namespace smart_heart {
namespace ui {

// Builds a stable, allocation-free presentation snapshot from core state.
// Text spans remain valid while the referenced archive and clock buffer live.
class UiViewModel {
public:
    UiSnapshot build(const core::MessageArchive& archive,
                     const core::LightingConfig& lighting,
                     bool connected,
                     TextSpan clockText) const;
};

}  // namespace ui
}  // namespace smart_heart
