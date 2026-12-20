#pragma once

#include "smart_heart/quick_action_metadata_provider.hpp"

namespace smart_heart {
namespace platform {

// Reads the provisioned device identity from NVS and creates event metadata
// only after the ESP32 system clock has been synchronized to UTC.
class Esp32QuickActionMetadataProvider : public core::IQuickActionMetadataProvider {
public:
    bool create(const std::string& quickActionId,
                core::QuickActionEvent& event) const override;
};

}  // namespace platform
}  // namespace smart_heart
