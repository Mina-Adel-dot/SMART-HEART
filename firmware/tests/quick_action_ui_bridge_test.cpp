#include "smart_heart/quick_action_ui_bridge.hpp"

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
        lastFrame = frame;
        return true;
    }
    std::string lastFrame;
};

core::QuickActionEvent metadata(const std::string& id) {
    core::QuickActionEvent event;
    event.eventId = id;
    event.deviceId = "smart-heart-01";
    event.createdAt = "2026-12-20T00:00:00.000Z";
    return event;
}

}  // namespace

int main() {
    MemoryStorage storage;
    core::QuickActionQueue queue(storage);
    assert(queue.load() == core::QuickActionQueueStatus::Ok);
    FakeTransport transport;
    core::QuickActionOutbox outbox(queue, transport);
    ui::QuickActionUiBridge bridge(outbox);

    const ui::QuickActionItem actions[] = {
        ui::QuickActionItem::ThinkingOfYou,
        ui::QuickActionItem::MissYou,
        ui::QuickActionItem::ThankYou,
        ui::QuickActionItem::GoodNight,
        ui::QuickActionItem::MessageMe
    };
    const char* expectedIds[] = {
        "thinking_of_you", "miss_you", "thank_you", "good_night", "send_message"
    };

    for (std::size_t i = 0; i < 5; ++i) {
        const std::string eventId =
            "123e4567-e89b-12d3-a456-42661417401" + std::to_string(i);
        assert(bridge.enqueue(actions[i], metadata(eventId)) ==
               core::QuickActionQueueStatus::Ok);
        core::QuickActionEvent queued;
        assert(queue.size() == i + 1);
        assert(queue.peek(queued));
        if (i == 0) {
            assert(queued.quickActionId == expectedIds[i]);
        }
    }

    core::QuickActionQueue restored(storage);
    assert(restored.load() == core::QuickActionQueueStatus::Ok);
    assert(restored.size() == 5);

    core::QuickActionEvent pending;
    assert(restored.peek(pending));
    assert(pending.quickActionId == "thinking_of_you");

    assert(bridge.enqueue(ui::QuickActionItem::None,
                          metadata("123e4567-e89b-12d3-a456-426614174099")) ==
           core::QuickActionQueueStatus::InvalidEvent);
    assert(queue.size() == 5);

    storage.failWrites = true;
    assert(bridge.enqueue(ui::QuickActionItem::MissYou,
                          metadata("123e4567-e89b-12d3-a456-426614174098")) ==
           core::QuickActionQueueStatus::StorageError);
    assert(queue.size() == 5);
    return 0;
}
