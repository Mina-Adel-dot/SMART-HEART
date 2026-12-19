#include "smart_heart/quick_action_outbox.hpp"

#include <cassert>
#include <cstdint>
#include <string>
#include <vector>

using namespace smart_heart::core;

namespace {

class MemoryStorage : public IArchiveStorage {
public:
    StorageStatus read(std::vector<std::uint8_t>& data) override {
        if (!hasData) return StorageStatus::NotFound;
        data = bytes;
        return StorageStatus::Ok;
    }

    StorageStatus write(const std::vector<std::uint8_t>& data) override {
        if (failWrites) return StorageStatus::IoError;
        bytes = data;
        hasData = true;
        return StorageStatus::Ok;
    }

    StorageStatus clear() override {
        bytes.clear();
        hasData = false;
        return StorageStatus::Ok;
    }

    bool hasData = false;
    bool failWrites = false;
    std::vector<std::uint8_t> bytes;
};

class FakeTransport : public IQuickActionFrameTransport {
public:
    bool sendTextFrame(const std::string& frame) override {
        ++sendCount;
        lastFrame = frame;
        return allowSend;
    }

    bool allowSend = true;
    unsigned int sendCount = 0;
    std::string lastFrame;
};

QuickActionEvent makeEvent() {
    QuickActionEvent event;
    event.eventId = "123e4567-e89b-12d3-a456-426614174010";
    event.deviceId = "smart-heart-01";
    event.quickActionId = "miss_you";
    event.catalogVersion = 1;
    event.createdAt = "2026-12-20T00:00:00.000Z";
    return event;
}

}  // namespace

int main() {
    MemoryStorage storage;
    QuickActionQueue queue(storage);
    assert(queue.load() == QuickActionQueueStatus::Ok);

    FakeTransport transport;
    QuickActionOutbox outbox(queue, transport);

    assert(outbox.dispatchNext() == QuickActionDispatchStatus::Empty);
    assert(outbox.enqueue(makeEvent()) == QuickActionQueueStatus::Ok);
    assert(queue.size() == 1);

    transport.allowSend = false;
    assert(outbox.dispatchNext() == QuickActionDispatchStatus::TransportError);
    assert(queue.size() == 1);

    transport.allowSend = true;
    assert(outbox.dispatchNext() == QuickActionDispatchStatus::Sent);
    assert(transport.sendCount == 2);
    assert(transport.lastFrame.find("\"type\":\"device.quick_action\"") !=
           std::string::npos);
    assert(queue.size() == 1);  // Sending is not Cloud acceptance.

    QuickActionQueue restored(storage);
    assert(restored.load() == QuickActionQueueStatus::Ok);
    assert(restored.size() == 1);

    assert(outbox.acknowledgeAccepted("123e4567-e89b-12d3-a456-426614174010") ==
           QuickActionQueueStatus::Ok);
    assert(queue.size() == 0);

    QuickActionQueue afterAck(storage);
    assert(afterAck.load() == QuickActionQueueStatus::Ok);
    assert(afterAck.size() == 0);

    return 0;
}
