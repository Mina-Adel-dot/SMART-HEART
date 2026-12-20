#include "smart_heart/quick_action_runtime_coordinator.hpp"

namespace smart_heart {
namespace runtime {

QuickActionRuntimeCoordinator::QuickActionRuntimeCoordinator(
    ui::DeviceUiSession& uiSession,
    const core::IQuickActionMetadataProvider& metadataProvider,
    ui::QuickActionUiBridge& bridge,
    core::QuickActionOutbox& outbox)
    : uiSession_(uiSession),
      metadataProvider_(metadataProvider),
      bridge_(bridge),
      outbox_(outbox) {}

QuickActionRuntimeStatus
QuickActionRuntimeCoordinator::processPendingUiAction() {
    const ui::QuickActionItem action = uiSession_.takeQuickAction();
    if (action == ui::QuickActionItem::None) {
        return QuickActionRuntimeStatus::NoAction;
    }

    const char* const actionId = ui::quickActionIdFor(action);
    if (actionId == nullptr) {
        return QuickActionRuntimeStatus::QueueRejected;
    }

    core::QuickActionEvent metadata;
    if (!metadataProvider_.create(actionId, metadata)) {
        return QuickActionRuntimeStatus::MetadataUnavailable;
    }

    const core::QuickActionQueueStatus queued = bridge_.enqueue(action, metadata);
    return queued == core::QuickActionQueueStatus::Ok
        ? QuickActionRuntimeStatus::Enqueued
        : QuickActionRuntimeStatus::QueueRejected;
}

QuickActionRuntimeStatus
QuickActionRuntimeCoordinator::dispatchPending(bool connected) {
    if (!connected) return QuickActionRuntimeStatus::WaitingForConnection;

    const core::QuickActionDispatchStatus status = outbox_.dispatchNext();
    switch (status) {
        case core::QuickActionDispatchStatus::Sent:
            return QuickActionRuntimeStatus::Sent;
        case core::QuickActionDispatchStatus::Empty:
            return QuickActionRuntimeStatus::NoAction;
        case core::QuickActionDispatchStatus::InvalidEvent:
        case core::QuickActionDispatchStatus::TransportError:
        case core::QuickActionDispatchStatus::QueueError:
        default:
            return QuickActionRuntimeStatus::DispatchFailed;
    }
}

}  // namespace runtime
}  // namespace smart_heart
