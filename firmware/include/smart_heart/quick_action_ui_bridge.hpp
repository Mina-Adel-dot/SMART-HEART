#pragma once

#include "smart_heart/device_ui.hpp"
#include "smart_heart/quick_action_outbox.hpp"

namespace smart_heart {
namespace ui {

// Bridges a typed UI action to the durable protocol-v1 outbox.
// The runtime supplies event identity, device identity and a trusted UTC time;
// this layer never invents identifiers or timestamps.
class QuickActionUiBridge {
public:
    explicit QuickActionUiBridge(core::QuickActionOutbox& outbox);

    core::QuickActionQueueStatus enqueue(
        QuickActionItem action, const core::QuickActionEvent& eventMetadata);

private:
    core::QuickActionOutbox& outbox_;
};

}  // namespace ui
}  // namespace smart_heart
