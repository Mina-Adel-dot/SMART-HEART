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
      outbox_(outbox),
      pendingAction_(ui::QuickActionItem::None),
      lastDispatchAtMs_(0),
      dispatchAttempted_(false),
      lastActionAttemptAtMs_(0),
      actionAttempted_(false) {}

QuickActionRuntimeStatus
QuickActionRuntimeCoordinator::processPendingUiAction(std::uint32_t nowMs) {
    if (pendingAction_ == ui::QuickActionItem::None) {
        pendingAction_ = uiSession_.takeQuickAction();
    }
    const ui::QuickActionItem action = pendingAction_;
    if (action == ui::QuickActionItem::None) {
        return QuickActionRuntimeStatus::NoAction;
    }

    constexpr std::uint32_t kMetadataRetryIntervalMs = 1000;
    if (actionAttempted_ && nowMs - lastActionAttemptAtMs_ < kMetadataRetryIntervalMs) {
        return QuickActionRuntimeStatus::MetadataRetryDeferred;
    }
    actionAttempted_ = true;
    lastActionAttemptAtMs_ = nowMs;

    const char* const actionId = ui::quickActionIdFor(action);
    if (actionId == nullptr) {
        return QuickActionRuntimeStatus::QueueRejected;
    }

    core::QuickActionEvent metadata;
    if (!metadataProvider_.create(actionId, metadata)) {
        return QuickActionRuntimeStatus::MetadataUnavailable;
    }

    const core::QuickActionQueueStatus queued = bridge_.enqueue(action, metadata);
    if (queued != core::QuickActionQueueStatus::Ok) {
        return QuickActionRuntimeStatus::QueueRejected;
    }
    pendingAction_ = ui::QuickActionItem::None;
    actionAttempted_ = false;
    return QuickActionRuntimeStatus::Enqueued;
}

QuickActionRuntimeStatus
QuickActionRuntimeCoordinator::dispatchPending(bool connected, std::uint32_t nowMs) {
    if (!connected) {
        dispatchAttempted_ = false;
        return QuickActionRuntimeStatus::WaitingForConnection;
    }
    constexpr std::uint32_t kRetryIntervalMs = 5000;
    if (dispatchAttempted_ && nowMs - lastDispatchAtMs_ < kRetryIntervalMs) {
        return QuickActionRuntimeStatus::RetryDeferred;
    }
    dispatchAttempted_ = true;
    lastDispatchAtMs_ = nowMs;
    const core::QuickActionDispatchStatus status = outbox_.dispatchNext();
    switch (status) {
        case core::QuickActionDispatchStatus::Sent:
            return QuickActionRuntimeStatus::Sent;
        case core::QuickActionDispatchStatus::Empty:
            // An empty queue is not a failed dispatch. Clear the retry gate so
            // a newly enqueued action can be sent immediately on the next loop.
            dispatchAttempted_ = false;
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
