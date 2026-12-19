#include "smart_heart/device_protocol_dispatcher.hpp"

#include <cassert>
#include <string>
#include <vector>

using namespace smart_heart::core;

namespace {

class MemoryStorage : public IArchiveStorage {
public:
    std::vector<std::uint8_t> bytes;
    bool exists = false;
    bool failWrite = false;
    StorageStatus read(std::vector<std::uint8_t>& output) override {
        if (!exists) return StorageStatus::NotFound;
        output = bytes;
        return StorageStatus::Ok;
    }
    StorageStatus write(const std::vector<std::uint8_t>& input) override {
        if (failWrite) return StorageStatus::IoError;
        bytes = input;
        exists = true;
        return StorageStatus::Ok;
    }
    StorageStatus clear() override {
        bytes.clear();
        exists = false;
        return StorageStatus::Ok;
    }
};

class FakeStore : public IIncomingMessageStore {
public:
    std::vector<std::string> eventIds;
    bool persistIdempotently(const Message& message) override {
        for (const std::string& id : eventIds) if (id == message.eventId) return true;
        eventIds.push_back(message.eventId);
        return true;
    }
};

class FakeTransport : public IQuickActionFrameTransport {
public:
    bool send = true;
    std::vector<std::string> frames;
    bool sendTextFrame(const std::string& frame) override {
        if (!send) return false;
        frames.push_back(frame);
        return true;
    }
};

const char* kEventId = "11111111-1111-4111-8111-111111111111";
const char* kMessageId = "22222222-2222-4222-8222-222222222222";
const char* kDeviceId = "device_01";
const char* kNow = "2026-12-20T10:00:00.000Z";

}  // namespace

int main() {
    MemoryStorage storage;
    QuickActionQueue queue(storage);
    assert(queue.load() == QuickActionQueueStatus::Ok);
    FakeTransport transport;
    QuickActionOutbox outbox(queue, transport);
    FakeStore store;
    IncomingMessageHandler incoming(store, transport);
    DeviceProtocolDispatcher dispatcher(kDeviceId, incoming, outbox);

    const std::string command =
        "{\"type\":\"command.message\",\"payload\":{"
        "\"schemaVersion\":1,\"eventId\":\"11111111-1111-4111-8111-111111111111\","
        "\"deviceId\":\"device_01\",\"messageId\":\"22222222-2222-4222-8222-222222222222\","
        "\"createdAt\":\"2026-12-20T09:59:00.000Z\",\"sender\":\"Owner\","
        "\"content\":\"Hello \\u2764\",\"delivery\":\"pending\"}}";
    assert(dispatcher.handleFrame(command, kNow) == DeviceFrameStatus::MessageAccepted);
    assert(store.eventIds.size() == 1);
    assert(transport.frames.size() == 1);
    assert(transport.frames[0].find("\"status\":\"accepted\"") != std::string::npos);

    assert(dispatcher.handleFrame(command, kNow) == DeviceFrameStatus::MessageAccepted);
    assert(store.eventIds.size() == 1);

    const std::string wrongDevice =
        "{\"type\":\"command.message\",\"payload\":{"
        "\"schemaVersion\":1,\"eventId\":\"11111111-1111-4111-8111-111111111111\","
        "\"deviceId\":\"another_device\",\"messageId\":\"22222222-2222-4222-8222-222222222222\","
        "\"createdAt\":\"2026-12-20T09:59:00.000Z\",\"content\":\"Hello\","
        "\"delivery\":\"pending\"}}";
    assert(dispatcher.handleFrame(wrongDevice, kNow) == DeviceFrameStatus::WrongDevice);

    const std::string accepted =
        "{\"type\":\"device.quick_action.accepted\",\"payload\":{"
        "\"schemaVersion\":1,\"eventId\":\"33333333-3333-4333-8333-333333333333\","
        "\"messageId\":\"44444444-4444-4444-8444-444444444444\","
        "\"acceptedAt\":\"2026-12-20T10:00:01.000Z\",\"duplicate\":false}}";
    QuickActionEvent event;
    event.eventId = "33333333-3333-4333-8333-333333333333";
    event.deviceId = kDeviceId;
    event.quickActionId = "thinking_of_you";
    event.createdAt = kNow;
    assert(queue.enqueue(event) == QuickActionQueueStatus::Ok);
    assert(dispatcher.handleFrame(accepted, kNow) == DeviceFrameStatus::QuickActionAccepted);
    assert(queue.size() == 0);
    assert(dispatcher.handleFrame(accepted, kNow) == DeviceFrameStatus::DuplicateQuickActionAcceptance);

    assert(dispatcher.handleFrame("{bad", kNow) == DeviceFrameStatus::InvalidJson);
    assert(dispatcher.handleFrame(command, "bad-time") == DeviceFrameStatus::InvalidTimestamp);
    assert(dispatcher.handleFrame(command + " ", kNow) == DeviceFrameStatus::MessageAccepted);
    assert(dispatcher.handleFrame(std::string(8193, 'x'), kNow) == DeviceFrameStatus::InvalidFrame);
    assert(dispatcher.handleFrame("{\"type\":\"unknown\",\"payload\":{}}", kNow) ==
           DeviceFrameStatus::UnsupportedFrame);
    assert(dispatcher.handleFrame(
        "{\"type\":\"command.message\",\"type\":\"command.message\",\"payload\":{}}", kNow) ==
        DeviceFrameStatus::InvalidJson);
    return 0;
}
