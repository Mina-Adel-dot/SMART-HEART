#include "smart_heart/quick_action_ui_bridge.hpp"

#include <string>

namespace smart_heart {
namespace ui {

QuickActionUiBridge::QuickActionUiBridge(core::QuickActionOutbox& outbox)
    : outbox_(outbox) {}

core::QuickActionQueueStatus QuickActionUiBridge::enqueue(
    QuickActionItem action, const core::QuickActionEvent& eventMetadata) {
    const char* actionId = quickActionIdFor(action);
    if (actionId == nullptr) {
        return core::QuickActionQueueStatus::InvalidEvent;
    }

    core::QuickActionEvent event = eventMetadata;
    event.quickActionId = actionId;
    return outbox_.enqueue(event);
}

}  // namespace ui
}  // namespace smart_heart
