#include "smart_heart/message_codec.hpp"
#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>
using smart_heart::core::DeliveryState;
using smart_heart::core::Message;
using smart_heart::core::MessageCodecError;
using smart_heart::core::decodeMessage;
using smart_heart::core::encodeMessage;
int main() {
    Message original;
    original.eventId = "123e4567-e89b-12d3-a456-426614174000";
    original.deviceId = "smart-heart-01";
    original.messageId = "123e4567-e89b-12d3-a456-426614174001";
    original.createdAt = "2026-12-08T12:30:00Z";
    original.sender = "Mina";
    original.content = "Hello, قلب!";
    original.delivery = DeliveryState::Delivered;
    const auto encoded = encodeMessage(original);
    assert(encoded.isSuccess());
    const auto decoded = decodeMessage(encoded.bytes);
    assert(decoded.isSuccess());
    assert(decoded.message.schemaVersion == original.schemaVersion);
    assert(decoded.message.eventId == original.eventId);
    assert(decoded.message.deviceId == original.deviceId);
    assert(decoded.message.messageId == original.messageId);
    assert(decoded.message.createdAt == original.createdAt);
    assert(decoded.message.sender == original.sender);
    assert(decoded.message.content == original.content);
    assert(decoded.message.delivery == original.delivery);
    Message maximum = original;
    maximum.content.clear();
    for (int i = 0; i < 2000; ++i) maximum.content += "\\xF0\\x9F\\x92\\x96";
    const auto maximumEncoded = encodeMessage(maximum);
    assert(maximumEncoded.isSuccess());
    const auto maximumDecoded = decodeMessage(maximumEncoded.bytes);
    assert(maximumDecoded.isSuccess());
    assert(maximumDecoded.message.content == maximum.content);

    std::vector<std::uint8_t> truncated(encoded.bytes.begin(), encoded.bytes.end() - 1);
    assert(decodeMessage(truncated).error == MessageCodecError::TruncatedData);
    std::vector<std::uint8_t> badHeader = encoded.bytes;
    badHeader[0] = 'X';
    assert(decodeMessage(badHeader).error == MessageCodecError::InvalidHeader);
    std::vector<std::uint8_t> badVersion = encoded.bytes;
    badVersion[4] = 2;
    assert(decodeMessage(badVersion).error == MessageCodecError::UnsupportedFormatVersion);
    std::vector<std::uint8_t> trailing = encoded.bytes;
    trailing.push_back(0);
    assert(decodeMessage(trailing).error == MessageCodecError::TrailingData);
    Message invalid = original;
    invalid.content.clear();
    assert(encodeMessage(invalid).error == MessageCodecError::InvalidMessage);
    std::vector<std::uint8_t> badDelivery = encoded.bytes;
    badDelivery[8] = 9;
    assert(decodeMessage(badDelivery).error == MessageCodecError::InvalidDeliveryState);
    std::cout << "Message codec tests passed\n";
    return 0;
}
