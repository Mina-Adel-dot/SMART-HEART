#include "smart_heart/quick_action_runtime_coordinator.hpp"

#include <cassert>
#include <cstdint>
#include <string>
#include <vector>

using namespace smart_heart;

namespace {

class MemoryStorage : public core::IArchiveStorage {
public:
    core::StorageStatus read(std::vector<std::uint8_t>& data) override {
        if (!hasData) return core::StorageStatus::NotFound;
        data = bytes;
        return core::StorageStatus::Ok;
    }
    core::StorageStatus write(const std::vector<std::uint8_t>& data) override {
        if (failWrites) return core::StorageStatus::IoError;
        bytes = data;
        hasData = true;
        return core::StorageStatus::Ok;
    }
    core::StorageStatus clear() override {
        bytes.clear();
        hasData = false;
        return core::StorageStatus::Ok;
    }

    bool hasData = false;
    bool failWrites = false;
    std::vector<std::uint8_t> bytes;
};

class FakeTransport : public core::IQuickActionFrameTransport {
public:
    bool sendTextFrame(const std::string& frame) override {
        if (!connected || failSend) return false;
        lastFrame = frame;
        ++sendCount;
        return true;
    }

    bool connected = false;
    bool failSend = false;
    unsigned int sendCount = 0;
    std::string lastFrame;
};

class FakeMetadataProvider : public core::IQuickActionMetadataProvider {
public:
    bool create(const std::string& quickActionId,
                core::QuickActionEvent& event) const override {
        if (!available) return false;
        core::QuickActionEvent candidate;
        candidate.eventId = "123e4567-e89b-12d3-a456-426614174001";
        candidate.deviceId = "smart-heart-01";
        candidate.quickActionId = quickActionId;
        candidate.createdAt = "2026-12-20T00:00:00Z";
        event = candidate;
        return true;
    }

    bool available = true;
};

}  // namespace

int main() {
    MemoryStorage storage;
    core::QuickActionQueue queue(storage);
    assert(queue.load() == core::QuickActionQueueStatus::Ok);

    FakeTransport transport;
    core::QuickActionOutbox outbox(queue, transport);
    ui::QuickActionUiBridge bridge(outbox);
    ui::DeviceUiSession session;
    FakeMetadataProvider metadata;
    runtime::QuickActionRuntimeCoordinator runtime(
        session, metadata, bridge, outbox);

    // No UI event must be a no-op.
    assert(runtime.processPendingUiAction(0) ==
           runtime::QuickActionRuntimeStatus::NoAction);
    assert(queue.size() == 0);

    // Metadata failure must not enqueue a partially identified event.
    metadata.available = false;
    assert(session.updateTouch(true, {363, 431},
        {100, 1100, 200, 1000, ui::DisplayRotation::Deg0}, 10) == false);
    // Navigate to Quick Actions, respecting the touch debounce/release cycle.
    const ui::TouchCalibration calibration{
        100, 1100, 200, 1000, ui::DisplayRotation::Deg0
    };
    const ui::RawTouchPoint quickActionsNavigation{413, 903};
    session.updateTouch(false, quickActionsNavigation, calibration, 50);
    session.updateTouch(false, quickActionsNavigation, calibration, 80);
    session.updateTouch(true, quickActionsNavigation, calibration, 90);
    session.updateTouch(true, quickActionsNavigation, calibration, 120);
    assert(session.navigation().currentScreen() == ui::Screen::QuickActions);

    const ui::RawTouchPoint thinkingOfYou{363, 431};
    session.updateTouch(false, thinkingOfYou, calibration, 130);
    session.updateTouch(false, thinkingOfYou, calibration, 160);
    session.updateTouch(true, thinkingOfYou, calibration, 170);
    session.updateTouch(true, thinkingOfYou, calibration, 200);
    assert(runtime.processPendingUiAction(200) ==
           runtime::QuickActionRuntimeStatus::MetadataUnavailable);
    assert(queue.size() == 0);

    // The coordinator retains the typed action while trusted metadata is unavailable.
    metadata.available = true;
    assert(runtime.processPendingUiAction(201) ==
           runtime::QuickActionRuntimeStatus::MetadataRetryDeferred);
    assert(runtime.processPendingUiAction(1200) ==
           runtime::QuickActionRuntimeStatus::Enqueued);
    assert(queue.size() == 1);

    core::QuickActionEvent pending;
    assert(queue.peek(pending));
    assert(pending.quickActionId == "thinking_of_you");

    // Disconnected and failed transports preserve the durable item.
    assert(runtime.dispatchPending(false, 1000) ==
           runtime::QuickActionRuntimeStatus::WaitingForConnection);
    assert(queue.size() == 1);
    transport.connected = true;
    transport.failSend = true;
    assert(runtime.dispatchPending(true, 2000) ==
           runtime::QuickActionRuntimeStatus::DispatchFailed);
    assert(queue.size() == 1);
    assert(runtime.dispatchPending(true, 2001) ==
           runtime::QuickActionRuntimeStatus::RetryDeferred);
    assert(queue.size() == 1);

    // A successful socket send is not an ACK; the item remains until the
    // authenticated protocol dispatcher validates Cloud acceptance.
    transport.failSend = false;
    assert(runtime.dispatchPending(true, 7000) ==
           runtime::QuickActionRuntimeStatus::Sent);
    assert(queue.size() == 1);
    assert(transport.sendCount == 1);
    assert(outbox.acknowledgeAccepted(
        "123e4567-e89b-12d3-a456-426614174099") ==
        core::QuickActionQueueStatus::Duplicate);
    assert(queue.size() == 1);
    assert(outbox.acknowledgeAccepted(pending.eventId) ==
           core::QuickActionQueueStatus::Ok);
    assert(queue.size() == 0);

    // Once an empty outbox has been observed, a fresh action is not blocked
    // by the previous event's five-second retry window.
    assert(runtime.dispatchPending(true, 12000) ==
           runtime::QuickActionRuntimeStatus::NoAction);
    core::QuickActionEvent next;
    next.eventId = "123e4567-e89b-12d3-a456-426614174002";
    next.deviceId = "smart-heart-01";
    next.quickActionId = "miss_you";
    next.createdAt = "2026-12-20T00:01:00Z";
    assert(bridge.enqueue(ui::QuickActionItem::MissYou, next) ==
           core::QuickActionQueueStatus::Ok);
    assert(runtime.dispatchPending(true, 12001) ==
           runtime::QuickActionRuntimeStatus::Sent);
    assert(queue.size() == 1);
    assert(transport.sendCount == 2);

    return 0;
}
