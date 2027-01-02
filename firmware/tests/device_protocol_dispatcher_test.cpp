#include "smart_heart/device_protocol_dispatcher.hpp"
#include "smart_heart/lighting_controller.hpp"
#include "smart_heart/persistent_message_store.hpp"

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

class FakeMediaCommandHandler : public IDeviceMediaCommandHandler {
public:
    MediaCommandResult result = MediaCommandResult::Displayed;
    DeviceMediaCommand lastCommand;
    unsigned int calls = 0;
    MediaCommandResult handle(
        const DeviceMediaCommand& command,
        const std::string&) override {
        lastCommand = command;
        ++calls;
        return result;
    }
};

class FakeConfigurationStorage : public IDeviceConfigurationStorage {
public:
    bool exists = false;
    bool failWrite = false;
    DeviceConfigurationRecord record;
    DeviceConfigurationStorageStatus load(DeviceConfigurationRecord& output) override {
        if (!exists) return DeviceConfigurationStorageStatus::NotFound;
        output = record;
        return DeviceConfigurationStorageStatus::Ok;
    }
    DeviceConfigurationStorageStatus save(const DeviceConfigurationRecord& input) override {
        if (failWrite) return DeviceConfigurationStorageStatus::IoError;
        record = input;
        exists = true;
        return DeviceConfigurationStorageStatus::Ok;
    }
};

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
    FakeConfigurationStorage configurationStorage;
    DeviceConfigurationManager configurationManager(configurationStorage);
    assert(configurationManager.initialize() == DeviceConfigurationState::Ready);
    FakeMediaCommandHandler mediaHandler;
    DeviceProtocolDispatcher dispatcher(
        kDeviceId, incoming, outbox, &configurationManager, &mediaHandler);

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

    const std::string mediaCommand =
        "{\"type\":\"command.media\",\"payload\":{"
        "\"schemaVersion\":1,"
        "\"eventId\":\"55555555-5555-4555-8555-555555555555\","
        "\"deviceId\":\"device_01\","
        "\"mediaId\":\"55555555-5555-4555-8555-555555555555\","
        "\"mimeType\":\"image/jpeg\",\"sizeBytes\":1024,"
        "\"sha256\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\","
        "\"createdAt\":\"2026-12-20T09:59:00.000Z\","
        "\"downloadPath\":\"/api/devices/device_01/media/55555555-5555-4555-8555-555555555555/content\"}}";
    assert(dispatcher.handleFrame(mediaCommand, kNow) == DeviceFrameStatus::MediaDisplayed);
    assert(mediaHandler.calls == 1);
    assert(mediaHandler.lastCommand.mediaId == "55555555-5555-4555-8555-555555555555");
    assert(transport.frames.back().find("\"type\":\"media.ack\"") != std::string::npos);
    assert(transport.frames.back().find("\"status\":\"displayed\"") != std::string::npos);

    mediaHandler.result = MediaCommandResult::Failed;
    assert(dispatcher.handleFrame(mediaCommand, kNow) == DeviceFrameStatus::MediaFailed);
    assert(transport.frames.back().find("\"status\":\"failed\"") != std::string::npos);
    assert(transport.frames.back().find("\"errorCode\":\"media_transfer_failed\"") != std::string::npos);

    mediaHandler.result = MediaCommandResult::Deferred;
    const std::size_t framesBeforeDeferred = transport.frames.size();
    assert(dispatcher.handleFrame(mediaCommand, kNow) == DeviceFrameStatus::MediaDeferred);
    assert(transport.frames.size() == framesBeforeDeferred);

    std::string unsafeMediaPath = mediaCommand;
    const std::string expectedMediaPath =
        "/api/devices/device_01/media/55555555-5555-4555-8555-555555555555/content";
    const std::size_t pathOffset = unsafeMediaPath.find(expectedMediaPath);
    assert(pathOffset != std::string::npos);
    unsafeMediaPath.replace(pathOffset, expectedMediaPath.size(),
        "https://attacker.invalid/image.jpg");
    assert(dispatcher.handleFrame(unsafeMediaPath, kNow) == DeviceFrameStatus::InvalidFrame);
    assert(mediaHandler.calls == 3);

    const std::string wrongMediaDevice =
        "{\"type\":\"command.media\",\"payload\":{"
        "\"schemaVersion\":1,"
        "\"eventId\":\"55555555-5555-4555-8555-555555555555\","
        "\"deviceId\":\"another_device\","
        "\"mediaId\":\"55555555-5555-4555-8555-555555555555\","
        "\"mimeType\":\"image/jpeg\",\"sizeBytes\":1024,"
        "\"sha256\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\","
        "\"createdAt\":\"2026-12-20T09:59:00.000Z\","
        "\"downloadPath\":\"/api/devices/another_device/media/55555555-5555-4555-8555-555555555555/content\"}}";
    assert(dispatcher.handleFrame(wrongMediaDevice, kNow) == DeviceFrameStatus::WrongDevice);
    assert(mediaHandler.calls == 3);

    DeviceProtocolDispatcher failClosedDispatcher(
        kDeviceId, incoming, outbox, &configurationManager, nullptr);
    const std::size_t framesBeforeFailClosed = transport.frames.size();
    assert(failClosedDispatcher.handleFrame(mediaCommand, kNow) == DeviceFrameStatus::MediaDeferred);
    assert(transport.frames.size() == framesBeforeFailClosed);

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

    const std::string acceptanceWithUnexpectedField =
        "{\"type\":\"device.quick_action.accepted\",\"payload\":{"
        "\"schemaVersion\":1,\"eventId\":\"33333333-3333-4333-8333-333333333333\","
        "\"messageId\":\"44444444-4444-4444-8444-444444444444\","
        "\"acceptedAt\":\"2026-12-20T10:00:01.000Z\",\"duplicate\":false,"
        "\"unexpected\":true}}";
    assert(dispatcher.handleFrame(acceptanceWithUnexpectedField, kNow) ==
           DeviceFrameStatus::InvalidFrame);
    assert(queue.size() == 1);

    const std::string acceptanceMissingDuplicate =
        "{\"type\":\"device.quick_action.accepted\",\"payload\":{"
        "\"schemaVersion\":1,\"eventId\":\"33333333-3333-4333-8333-333333333333\","
        "\"messageId\":\"44444444-4444-4444-8444-444444444444\","
        "\"acceptedAt\":\"2026-12-20T10:00:01.000Z\"}}";
    assert(dispatcher.handleFrame(acceptanceMissingDuplicate, kNow) ==
           DeviceFrameStatus::InvalidFrame);
    assert(queue.size() == 1);

    assert(dispatcher.handleFrame(accepted, kNow) == DeviceFrameStatus::QuickActionAccepted);
    assert(queue.size() == 0);
    assert(dispatcher.handleFrame(accepted, kNow) == DeviceFrameStatus::DuplicateQuickActionAcceptance);

    const std::string configCommand =
        "{\"type\":\"command.config\",\"payload\":{"
        "\"schemaVersion\":1,\"version\":1,"
        "\"updatedAt\":\"2026-12-20T10:00:00.000Z\","
        "\"config\":{"
          "\"lighting\":{\"mode\":\"custom\",\"preset\":\"rose\","
            "\"color\":{\"red\":255,\"green\":64,\"blue\":128},"
            "\"brightness\":55,\"effect\":\"pulse\",\"periodMs\":1800},"
          "\"ambient\":{\"enabled\":true,"
            "\"quietHours\":{\"enabled\":true,\"start\":\"23:00\",\"end\":\"07:30\"}},"
          "\"privacy\":{\"pinEnabled\":false,\"hideSecretMessagePreviews\":true}"
        "}}}";
    assert(dispatcher.handleFrame(configCommand, kNow) == DeviceFrameStatus::ConfigurationApplied);
    assert(configurationManager.version() == 1);
    assert(configurationManager.configuration().brightness == 55);
    assert(configurationManager.configuration().quietHoursStartMinute == 1380);
    assert(transport.frames.back().find("\"type\":\"config.ack\"") != std::string::npos);
    assert(transport.frames.back().find("\"status\":\"applied\"") != std::string::npos);
    assert(dispatcher.handleFrame(configCommand, kNow) == DeviceFrameStatus::DuplicateConfiguration);

    const std::string invalidConfigCommand =
        "{\"type\":\"command.config\",\"payload\":{"
        "\"schemaVersion\":1,\"version\":2,"
        "\"updatedAt\":\"2026-12-20T10:00:00.000Z\","
        "\"config\":{\"lighting\":{},\"ambient\":{},\"privacy\":{}}}}";
    assert(dispatcher.handleFrame(invalidConfigCommand, kNow) == DeviceFrameStatus::ConfigurationRejected);
    assert(transport.frames.back().find("\"status\":\"rejected\"") != std::string::npos);

    // A long decimal integer must be rejected before any accumulator can wrap
    // and turn it into an apparently small configuration value.
    const std::string overflowingIntegerConfig =
        "{\"type\":\"command.config\",\"payload\":{"
        "\"schemaVersion\":1,\"version\":2,"
        "\"updatedAt\":\"2026-12-20T10:00:00.000Z\","
        "\"config\":{"
          "\"lighting\":{\"mode\":\"custom\",\"preset\":\"rose\","
            "\"color\":{\"red\":255,\"green\":64,\"blue\":128},"
            "\"brightness\":18446744073709551616000000000000000000000,"
            "\"effect\":\"pulse\",\"periodMs\":1800},"
          "\"ambient\":{\"enabled\":true,"
            "\"quietHours\":{\"enabled\":true,\"start\":\"23:00\",\"end\":\"07:30\"}},"
          "\"privacy\":{\"pinEnabled\":false,\"hideSecretMessagePreviews\":true}"
        "}}}";
    assert(dispatcher.handleFrame(overflowingIntegerConfig, kNow) ==
           DeviceFrameStatus::ConfigurationRejected);
    assert(configurationManager.version() == 1);
    assert(transport.frames.back().find("\"status\":\"rejected\"") != std::string::npos);

    assert(dispatcher.handleFrame("{bad", kNow) == DeviceFrameStatus::InvalidJson);
    assert(dispatcher.handleFrame(command, "bad-time") == DeviceFrameStatus::InvalidTimestamp);
    assert(dispatcher.handleFrame(command + " ", kNow) == DeviceFrameStatus::MessageAccepted);
    assert(dispatcher.handleFrame(std::string(8193, 'x'), kNow) == DeviceFrameStatus::InvalidFrame);
    assert(dispatcher.handleFrame("{\"type\":\"unknown\",\"payload\":{}}", kNow) ==
           DeviceFrameStatus::UnsupportedFrame);
    assert(dispatcher.handleFrame(
        "{\"type\":\"command.message\",\"type\":\"command.message\",\"payload\":{}}", kNow) ==
        DeviceFrameStatus::InvalidJson);
    // Duplicate keys must be rejected inside nested payload objects as well.
    const std::string duplicateNestedKey =
        "{\"type\":\"command.message\",\"payload\":{"
        "\"schemaVersion\":1,"
        "\"eventId\":\"11111111-1111-4111-8111-111111111111\","
        "\"deviceId\":\"device_01\","
        "\"messageId\":\"22222222-2222-4222-8222-222222222222\","
        "\"createdAt\":\"2026-12-20T09:59:00.000Z\","
        "\"content\":\"first\",\"content\":\"second\","
        "\"delivery\":\"pending\"}}";
    assert(dispatcher.handleFrame(duplicateNestedKey, kNow) ==
           DeviceFrameStatus::InvalidJson);

    // End-to-end incoming-message lighting notification with PersistentMessageStore:
    // accepted, replayed after ACK failure, rejected, quiet hours, and config change.
    MemoryStorage archiveMemory;
    PersistentMessageStore persistentStore(archiveMemory);
    assert(persistentStore.initialize() == PersistentMessageStoreState::Ready);
    FakeTransport cueTransport;
    LightingConfig baseAmbient;
    baseAmbient.effect = LightingEffect::Breathing;
    baseAmbient.color = HeartColorPreset::RubyRed;
    baseAmbient.periodMs = 4000;
    LightingController cueController(baseAmbient);
    std::uint32_t simulatedNowMs = 1000;

    class DispatcherLightingObserver final : public IIncomingMessageObserver {
    public:
        DispatcherLightingObserver(LightingController& controller, std::uint32_t& nowMs)
            : controller_(controller), nowMs_(nowMs), triggers(0) {}
        void onMessagePersisted(const Message& msg) override {
            if (controller_.notifyIncomingMessage(msg.eventId, nowMs_)) {
                ++triggers;
            }
        }
        LightingController& controller_;
        std::uint32_t& nowMs_;
        unsigned int triggers;
    };

    DispatcherLightingObserver cueObserver(cueController, simulatedNowMs);
    IncomingMessageHandler cueIncoming(persistentStore, cueTransport, &cueObserver);
    FakeConfigurationStorage cueConfigStorage;
    DeviceConfigurationManager cueConfigManager(cueConfigStorage);
    assert(cueConfigManager.initialize() == DeviceConfigurationState::Ready);
    QuickActionQueue cueQueue(archiveMemory);
    QuickActionOutbox cueOutbox(cueQueue, cueTransport);
    DeviceProtocolDispatcher cueDispatcher(
        "device_01", cueIncoming, cueOutbox, &cueConfigManager);

    // Persisted message triggers cue even when ACK transport fails; replay does not.
    cueTransport.send = false;
    const std::string cueMsg1 =
        "{\"type\":\"command.message\",\"payload\":{"
        "\"schemaVersion\":1,"
        "\"eventId\":\"aaaa1111-1111-4111-8111-111111111111\","
        "\"deviceId\":\"device_01\","
        "\"messageId\":\"bbbb1111-1111-4111-8111-111111111111\","
        "\"createdAt\":\"2026-12-20T10:01:00.000Z\","
        "\"content\":\"Thinking of you\","
        "\"delivery\":\"pending\"}}";
    assert(cueDispatcher.handleFrame(cueMsg1, kNow) ==
           DeviceFrameStatus::MessagePersistedAckPending);
    assert(cueObserver.triggers == 1);
    assert(cueController.isMessageCueActive());

    simulatedNowMs += kIncomingMessageCueDurationMs;
    cueController.update(simulatedNowMs);
    assert(!cueController.isMessageCueActive());

    cueTransport.send = true;
    assert(cueDispatcher.handleFrame(cueMsg1, kNow) == DeviceFrameStatus::MessageAccepted);
    assert(cueObserver.triggers == 1);
    assert(!cueController.isMessageCueActive());

    // Wrong-device, invalid-json, and storage-failed commands never trigger cue.
    const std::string wrongDeviceMsg =
        "{\"type\":\"command.message\",\"payload\":{"
        "\"schemaVersion\":1,"
        "\"eventId\":\"aaaa2222-2222-4222-8222-222222222222\","
        "\"deviceId\":\"other_device\","
        "\"messageId\":\"bbbb2222-2222-4222-8222-222222222222\","
        "\"createdAt\":\"2026-12-20T10:02:00.000Z\","
        "\"content\":\"Wrong target\","
        "\"delivery\":\"pending\"}}";
    assert(cueDispatcher.handleFrame(wrongDeviceMsg, kNow) == DeviceFrameStatus::WrongDevice);
    assert(cueObserver.triggers == 1);

    archiveMemory.failWrite = true;
    const std::string storageFailMsg =
        "{\"type\":\"command.message\",\"payload\":{"
        "\"schemaVersion\":1,"
        "\"eventId\":\"aaaa3333-3333-4333-8333-333333333333\","
        "\"deviceId\":\"device_01\","
        "\"messageId\":\"bbbb3333-3333-4333-8333-333333333333\","
        "\"createdAt\":\"2026-12-20T10:03:00.000Z\","
        "\"content\":\"Storage fail\","
        "\"delivery\":\"pending\"}}";
    assert(cueDispatcher.handleFrame(storageFailMsg, kNow) == DeviceFrameStatus::MessageRejected);
    assert(cueObserver.triggers == 1);
    archiveMemory.failWrite = false;

    // Quiet hours suppresses notification while still persisting the message.
    cueController.setNotificationAllowed(false, simulatedNowMs);
    const std::string quietMsg =
        "{\"type\":\"command.message\",\"payload\":{"
        "\"schemaVersion\":1,"
        "\"eventId\":\"aaaa4444-4444-4444-8444-444444444444\","
        "\"deviceId\":\"device_01\","
        "\"messageId\":\"bbbb4444-4444-4444-8444-444444444444\","
        "\"createdAt\":\"2026-12-20T10:04:00.000Z\","
        "\"content\":\"Quiet note\","
        "\"delivery\":\"pending\"}}";
    assert(cueDispatcher.handleFrame(quietMsg, kNow) == DeviceFrameStatus::MessageAccepted);
    assert(cueObserver.triggers == 1);
    assert(!cueController.isMessageCueActive());
    return 0;
}
