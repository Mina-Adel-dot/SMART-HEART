#pragma once

#include "smart_heart/message.hpp"
#include "smart_heart/quick_action_outbox.hpp"

#include <string>

namespace smart_heart {
namespace core {

enum class MessagePersistOutcome {
    Failed,
    NewlyPersisted,
    AlreadyPersisted
};

// Implementations must persist the message durably and deduplicate by eventId
// before returning true. RAM-only acceptance is not sufficient for an ACK.
class IIncomingMessageStore {
public:
    virtual ~IIncomingMessageStore() {}
    virtual bool persistIdempotently(const Message& message) = 0;
    virtual MessagePersistOutcome persistWithOutcome(const Message& message) {
        return persistIdempotently(message)
            ? MessagePersistOutcome::NewlyPersisted
            : MessagePersistOutcome::Failed;
    }
};

class IIncomingMessageObserver {
public:
    virtual ~IIncomingMessageObserver() {}
    virtual void onMessagePersisted(const Message& message) = 0;
};

enum class IncomingMessageStatus {
    Accepted,
    InvalidMessage,
    InvalidReceivedAt,
    PersistenceFailure,
    AckTransportFailure
};

class IncomingMessageHandler {
public:
    IncomingMessageHandler(
        IIncomingMessageStore& store,
        IQuickActionFrameTransport& transport,
        IIncomingMessageObserver* observer = nullptr);

    // receivedAt must come from a synchronized UTC clock. The handler sends
    // accepted only after durable, idempotent local persistence succeeds.
    IncomingMessageStatus handle(
        const Message& message,
        const std::string& receivedAt);

private:
    IIncomingMessageStore& store_;
    IQuickActionFrameTransport& transport_;
    IIncomingMessageObserver* observer_;
};

bool encodeAcceptedMessageAck(
    const Message& message,
    const std::string& receivedAt,
    std::string& output);

}  // namespace core
}  // namespace smart_heart
