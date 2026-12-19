#include "smart_heart/quick_action_queue.hpp"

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

QuickActionEvent makeEvent(const std::string& eventId,
                           const std::string& action = "miss_you") {
    QuickActionEvent event;
    event.eventId = eventId;
    event.deviceId = "smart-heart-01";
    event.quickActionId = action;
    event.catalogVersion = 1;
    event.createdAt = "2026-12-19T21:00:00.000Z";
    return event;
}
}

int main() {
    MemoryStorage storage;
    QuickActionQueue queue(storage, 2);

    assert(queue.enqueue(makeEvent("123e4567-e89b-12d3-a456-426614174000")) ==
           QuickActionQueueStatus::NotLoaded);
    assert(queue.load() == QuickActionQueueStatus::Ok);
    assert(queue.isLoaded());
    assert(queue.size() == 0);

    const QuickActionEvent first = makeEvent("123e4567-e89b-12d3-a456-426614174000");
    const QuickActionEvent second = makeEvent("123e4567-e89b-12d3-a456-426614174001",
                                               "good_night");

    std::string frame;
    assert(encodeQuickActionFrame(first, frame));
    assert(frame ==
        "{\\"type\\":\\"device.quick_action\\",\\"payload\\":{"
        "\\"schemaVersion\\":1,"
        "\\"eventId\\":\\"123e4567-e89b-12d3-a456-426614174000\\","
        "\\"deviceId\\":\\"smart-heart-01\\","
        "\\"quickActionId\\":\\"miss_you\\","
        "\\"catalogVersion\\":1,"
        "\\"createdAt\\":\\"2026-12-19T21:00:00.000Z\\""
        "}}");
    QuickActionEvent invalidFrame = first;
    invalidFrame.quickActionId = "free_text";
    assert(!encodeQuickActionFrame(invalidFrame, frame));
    assert(frame.empty());

    assert(queue.enqueue(first) == QuickActionQueueStatus::Ok);
    assert(queue.enqueue(first) == QuickActionQueueStatus::Duplicate);
    assert(queue.enqueue(second) == QuickActionQueueStatus::Ok);
    assert(queue.size() == 2);
    assert(queue.enqueue(makeEvent("123e4567-e89b-12d3-a456-426614174002")) ==
           QuickActionQueueStatus::Full);

    QuickActionEvent pending;
    assert(queue.peek(pending));
    assert(pending.eventId == first.eventId);

    QuickActionQueue restored(storage, 2);
    assert(restored.load() == QuickActionQueueStatus::Ok);
    assert(restored.size() == 2);
    assert(restored.peek(pending));
    assert(pending.quickActionId == "miss_you");

    assert(restored.acknowledge(first.eventId) == QuickActionQueueStatus::Ok);
    assert(restored.size() == 1);
    assert(restored.peek(pending));
    assert(pending.eventId == second.eventId);

    QuickActionQueue afterAck(storage, 2);
    assert(afterAck.load() == QuickActionQueueStatus::Ok);
    assert(afterAck.size() == 1);
    assert(afterAck.acknowledge(first.eventId) == QuickActionQueueStatus::Duplicate);

    const std::size_t oldSize = afterAck.size();
    storage.failWrites = true;
    assert(afterAck.enqueue(makeEvent("123e4567-e89b-12d3-a456-426614174003")) ==
           QuickActionQueueStatus::StorageError);
    assert(afterAck.size() == oldSize);
    assert(afterAck.acknowledge(second.eventId) == QuickActionQueueStatus::StorageError);
    assert(afterAck.size() == oldSize);

    MemoryStorage invalidStorage;
    QuickActionQueue invalidQueue(invalidStorage);
    assert(invalidQueue.load() == QuickActionQueueStatus::Ok);
    assert(invalidQueue.enqueue(makeEvent("not-a-uuid")) ==
           QuickActionQueueStatus::InvalidEvent);
    assert(invalidQueue.enqueue(makeEvent(
        "123e4567-e89b-12d3-a456-426614174004", "free_text")) ==
        QuickActionQueueStatus::InvalidEvent);

    MemoryStorage corruptStorage;
    corruptStorage.hasData = true;
    corruptStorage.bytes = { 'B', 'A', 'D', '!' };
    QuickActionQueue corruptQueue(corruptStorage);
    assert(corruptQueue.load() == QuickActionQueueStatus::CorruptData);
    assert(!corruptQueue.isLoaded());

    return 0;
}
