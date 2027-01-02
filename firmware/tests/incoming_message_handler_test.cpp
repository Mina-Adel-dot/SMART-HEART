#include "smart_heart/incoming_message_handler.hpp"

#include <cassert>
#include <string>
#include <vector>

using namespace smart_heart::core;

namespace {

class FakeStore : public IIncomingMessageStore {
public:
    bool shouldPersist = true;
    std::vector<std::string> eventIds;

    bool persistIdempotently(const Message& message) override {
        if (!shouldPersist) return false;
        for (std::size_t i = 0; i < eventIds.size(); ++i) {
            if (eventIds[i] == message.eventId) return true;
        }
        eventIds.push_back(message.eventId);
        return true;
    }
};

class FakeObserver : public IIncomingMessageObserver {
public:
    std::vector<std::string> notifiedEventIds;

    void onMessagePersisted(const Message& message) override {
        notifiedEventIds.push_back(message.eventId);
    }
};

class FakeTransport : public IQuickActionFrameTransport {
public:
    bool shouldSend = true;
    std::vector<std::string> frames;

    bool sendTextFrame(const std::string& frame) override {
        if (!shouldSend) return false;
        frames.push_back(frame);
        return true;
    }
};

Message validMessage() {
    Message message;
    message.schemaVersion = 1;
    message.eventId = "11111111-1111-4111-8111-111111111111";
    message.deviceId = "device_01";
    message.messageId = "22222222-2222-4222-8222-222222222222";
    message.createdAt = "2026-12-19T20:00:00.000Z";
    message.sender = "Owner";
    message.content = "Hello from the dashboard";
    message.delivery = DeliveryState::Pending;
    return message;
}

}  // namespace

int main() {
    const std::string receivedAt = "2026-12-19T20:00:01.000Z";
    FakeStore store;
    FakeTransport transport;
    IncomingMessageHandler handler(store, transport);
    Message message = validMessage();

    assert(handler.handle(message, receivedAt) == IncomingMessageStatus::Accepted);
    assert(store.eventIds.size() == 1);
    assert(transport.frames.size() == 1);
    assert(transport.frames[0] ==
        "{\"type\":\"ack\",\"payload\":{\"schemaVersion\":1,"
        "\"eventId\":\"11111111-1111-4111-8111-111111111111\","
        "\"deviceId\":\"device_01\","
        "\"receivedAt\":\"2026-12-19T20:00:01.000Z\","
        "\"status\":\"accepted\"}}");

    // Failed persistence must never acknowledge the command.
    store.shouldPersist = false;
    message.eventId = "33333333-3333-4333-8333-333333333333";
    message.messageId = "44444444-4444-4444-8444-444444444444";
    assert(handler.handle(message, receivedAt) == IncomingMessageStatus::PersistenceFailure);
    assert(transport.frames.size() == 1);

    // A failed ACK send leaves the durable record intact for idempotent replay.
    store.shouldPersist = true;
    transport.shouldSend = false;
    assert(handler.handle(message, receivedAt) == IncomingMessageStatus::AckTransportFailure);
    assert(store.eventIds.size() == 2);
    assert(handler.handle(message, receivedAt) == IncomingMessageStatus::AckTransportFailure);
    assert(store.eventIds.size() == 2);

    // Invalid messages and unsynchronized/invalid receipt timestamps are rejected.
    transport.shouldSend = true;
    message.deviceId = "../owner";
    assert(handler.handle(message, receivedAt) == IncomingMessageStatus::InvalidMessage);
    message = validMessage();
    assert(handler.handle(message, "not-a-timestamp") == IncomingMessageStatus::InvalidReceivedAt);

    std::string frame;
    assert(!encodeAcceptedMessageAck(message, "bad-time", frame));

    // Observer notifications must trigger after durable persistence even when
    // ACK transport fails, and must not trigger for rejected or duplicate sends.
    FakeStore observedStore;
    FakeTransport observedTransport;
    FakeObserver observer;
    IncomingMessageHandler observedHandler(observedStore, observedTransport, &observer);

    Message first = validMessage();
    observedTransport.shouldSend = false;
    assert(observedHandler.handle(first, receivedAt) ==
           IncomingMessageStatus::AckTransportFailure);
    assert(observer.notifiedEventIds.size() == 1);
    assert(observer.notifiedEventIds[0] == first.eventId);

    // Persistence failure must never trigger notification.
    observedStore.shouldPersist = false;
    Message failing = validMessage();
    failing.eventId = "55555555-5555-4555-8555-555555555555";
    failing.messageId = "66666666-6666-4666-8666-666666666666";
    assert(observedHandler.handle(failing, receivedAt) ==
           IncomingMessageStatus::PersistenceFailure);
    assert(observer.notifiedEventIds.size() == 1);

    // Invalid message / timestamp must never trigger notification.
    observedStore.shouldPersist = true;
    assert(observedHandler.handle(failing, "bad-time") ==
           IncomingMessageStatus::InvalidReceivedAt);
    assert(observer.notifiedEventIds.size() == 1);

    // A store returning AlreadyPersisted suppresses repeat observer firing.
    class DeduplicatingStore : public IIncomingMessageStore {
    public:
        std::vector<std::string> eventIds;
        bool persistIdempotently(const Message& msg) override {
            return persistWithOutcome(msg) != MessagePersistOutcome::Failed;
        }
        MessagePersistOutcome persistWithOutcome(const Message& msg) override {
            for (const std::string& id : eventIds) {
                if (id == msg.eventId) return MessagePersistOutcome::AlreadyPersisted;
            }
            eventIds.push_back(msg.eventId);
            return MessagePersistOutcome::NewlyPersisted;
        }
    };
    DeduplicatingStore dedupStore;
    FakeObserver dedupObserver;
    observedTransport.shouldSend = false;
    IncomingMessageHandler dedupHandler(dedupStore, observedTransport, &dedupObserver);
    assert(dedupHandler.handle(first, receivedAt) ==
           IncomingMessageStatus::AckTransportFailure);
    observedTransport.shouldSend = true;
    assert(dedupHandler.handle(first, receivedAt) == IncomingMessageStatus::Accepted);
    assert(dedupObserver.notifiedEventIds.size() == 1);
    return 0;
}
