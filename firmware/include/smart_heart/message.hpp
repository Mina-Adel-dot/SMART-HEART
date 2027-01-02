#pragma once

#include <cstdint>
#include <string>

namespace smart_heart {
namespace core {

enum class DeliveryState { Pending, Delivered, Read };

struct Message {
    unsigned int schemaVersion = 1;
    std::string eventId;
    std::string deviceId;
    std::string messageId;
    std::string createdAt;
    std::string sender;
    std::string content;
    DeliveryState delivery = DeliveryState::Pending;
};

enum class MessageValidationError {
    None, UnsupportedSchemaVersion, InvalidEventId, InvalidDeviceId,
    InvalidMessageId, InvalidCreatedAt, SenderTooLong, InvalidUtf8,
    EmptyContent, ContentTooLong, InvalidDeliveryState
};

struct MessageValidationResult {
    MessageValidationResult(MessageValidationError value = MessageValidationError::None)
        : error(value) {}
    MessageValidationError error;
    bool isValid() const { return error == MessageValidationError::None; }
};

MessageValidationResult validateMessage(const Message& message);
bool isValidUuid(const std::string& value);
bool isValidSha256(const std::string& value);
bool isValidDeviceId(const std::string& value);
bool isValidIso8601Timestamp(const std::string& value);
void appendUnsigned(std::string& output, std::uint32_t value);

}  // namespace core
}  // namespace smart_heart
