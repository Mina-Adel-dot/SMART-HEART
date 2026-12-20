#pragma once

#include "smart_heart/device_ui_session.hpp"

#include <cstdint>
#include "smart_heart/quick_action_metadata_provider.hpp"
#include "smart_heart/quick_action_outbox.hpp"
#include "smart_heart/quick_action_ui_bridge.hpp"

namespace smart_heart {
namespace runtime {

enum class QuickActionRuntimeStatus {
    NoAction,
    Enqueued,
    MetadataUnavailable,
    MetadataRetryDeferred,
    QueueRejected,
    Sent,
    WaitingForConnection,
    DispatchFailed,
    RetryDeferred
};

// Application-level composition of the hardware-neutral UI session,
// trusted metadata provider, durable outbox, and transport.
class QuickActionRuntimeCoordinator {
public:
    QuickActionRuntimeCoordinator(
        ui::DeviceUiSession& uiSession,
        const core::IQuickActionMetadataProvider& metadataProvider,
        ui::QuickActionUiBridge& bridge,
        core::QuickActionOutbox& outbox);

    QuickActionRuntimeStatus processPendingUiAction(std::uint32_t nowMs);
    QuickActionRuntimeStatus dispatchPending(bool connected, std::uint32_t nowMs);

private:
    ui::DeviceUiSession& uiSession_;
    const core::IQuickActionMetadataProvider& metadataProvider_;
    ui::QuickActionUiBridge& bridge_;
    core::QuickActionOutbox& outbox_;
    ui::QuickActionItem pendingAction_;
    std::uint32_t lastDispatchAtMs_;
    bool dispatchAttempted_;
    std::uint32_t lastActionAttemptAtMs_;
    bool actionAttempted_;
};

}  // namespace runtime
}  // namespace smart_heart
