#include "smart_heart/message.hpp"

#include <cassert>
#include <string>

using smart_heart::core::DeliveryState;
using smart_heart::core::Message;
using smart_heart::core::MessageValidationError;
using smart_heart::core::validateMessage;

static Message validMessage() {
    Message message;
    message.eventId = "123e4567-e89b-12d3-a456-426614174000";
    message.deviceId = "demo-heart_01";
    message.messageId = "123e4567-e89b-12d3-a456-426614174001";
    message.createdAt = "2026-12-08T12:00:00.000Z";
    message.sender = "Web App";
    message.content = "Every message brings you closer.";
    message.delivery = DeliveryState::Pending;
    return message;
}

int main() {
    Message message = validMessage();
    assert(validateMessage(message).isValid());

    message.schemaVersion = 2;
    assert(validateMessage(message).error == MessageValidationError::UnsupportedSchemaVersion);

    message = validMessage();
    message.deviceId = "invalid device id";
    assert(validateMessage(message).error == MessageValidationError::InvalidDeviceId);

    message = validMessage();
    message.content.clear();
    assert(validateMessage(message).error == MessageValidationError::EmptyContent);

    message = validMessage();
    message.content.assign(2001, 'x');
    assert(validateMessage(message).error == MessageValidationError::ContentTooLong);

    message = validMessage();
    message.createdAt = "not-a-timestamp";
    assert(validateMessage(message).error == MessageValidationError::InvalidCreatedAt);

    message = validMessage();
    message.createdAt = "2026-02-30T12:00:00Z";
    assert(validateMessage(message).error == MessageValidationError::InvalidCreatedAt);

    message = validMessage();
    message.delivery = static_cast<DeliveryState>(99);
    assert(validateMessage(message).error == MessageValidationError::InvalidDeliveryState);

    message = validMessage();
    message.content.assign(2000, 'x');
    assert(validateMessage(message).isValid());

    message = validMessage();
    message.content.clear();
    for (int i = 0; i < 2000; ++i) message.content += "\xD9\x85";
    assert(validateMessage(message).isValid());
    message.content += "\xD9\x85";
    assert(validateMessage(message).error == MessageValidationError::ContentTooLong);

    message = validMessage();
    message.content = std::string("\xC0\xAF", 2);
    assert(validateMessage(message).error == MessageValidationError::InvalidUtf8);

    return 0;
}
