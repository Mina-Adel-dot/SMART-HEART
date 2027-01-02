#include "smart_heart/incoming_message_handler.hpp"

namespace smart_heart {
namespace core {
namespace {

void appendJsonString(const std::string& value, std::string& output) {
    output.push_back('"');
    for (std::size_t i = 0; i < value.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(value[i]);
        switch (c) {
            case '"': output += "\\\""; break;
            case '\\': output += "\\\\"; break;
            case '\b': output += "\\b"; break;
            case '\f': output += "\\f"; break;
            case '\n': output += "\\n"; break;
            case '\r': output += "\\r"; break;
            case '\t': output += "\\t"; break;
            default:
                if (c < 0x20) {
                    const char hex[] = "0123456789abcdef";
                    output += "\\u00";
                    output.push_back(hex[(c >> 4) & 0x0F]);
                    output.push_back(hex[c & 0x0F]);
                } else {
                    output.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    output.push_back('"');
}

}  // namespace

IncomingMessageHandler::IncomingMessageHandler(
    IIncomingMessageStore& store,
    IQuickActionFrameTransport& transport,
    IIncomingMessageObserver* observer)
    : store_(store), transport_(transport), observer_(observer) {}

bool encodeAcceptedMessageAck(
    const Message& message,
    const std::string& receivedAt,
    std::string& output) {
    if (!validateMessage(message).isValid() ||
        !isValidIso8601Timestamp(receivedAt)) {
        return false;
    }

    output = "{\"type\":\"ack\",\"payload\":{\"schemaVersion\":1,\"eventId\":";
    appendJsonString(message.eventId, output);
    output += ",\"deviceId\":";
    appendJsonString(message.deviceId, output);
    output += ",\"receivedAt\":";
    appendJsonString(receivedAt, output);
    output += ",\"status\":\"accepted\"}}";
    return true;
}

IncomingMessageStatus IncomingMessageHandler::handle(
    const Message& message,
    const std::string& receivedAt) {
    if (!validateMessage(message).isValid()) {
        return IncomingMessageStatus::InvalidMessage;
    }
    if (!isValidIso8601Timestamp(receivedAt)) {
        return IncomingMessageStatus::InvalidReceivedAt;
    }
    const MessagePersistOutcome persistOutcome = store_.persistWithOutcome(message);
    if (persistOutcome == MessagePersistOutcome::Failed) {
        // Do not ACK. Cloud must retain and replay this command.
        return IncomingMessageStatus::PersistenceFailure;
    }
    if (persistOutcome == MessagePersistOutcome::NewlyPersisted &&
        observer_ != nullptr) {
        observer_->onMessagePersisted(message);
    }

    std::string frame;
    if (!encodeAcceptedMessageAck(message, receivedAt, frame)) {
        return IncomingMessageStatus::InvalidMessage;
    }
    if (!transport_.sendTextFrame(frame)) {
        // The durable copy remains. A Cloud replay is safe because the store
        // contract requires idempotency by eventId.
        return IncomingMessageStatus::AckTransportFailure;
    }
    return IncomingMessageStatus::Accepted;
}

}  // namespace core
}  // namespace smart_heart
