#pragma once
#include "smart_heart/message.hpp"
#include <cstdint>
#include <vector>
namespace smart_heart {
namespace core {
enum class MessageCodecError { None, InvalidMessage, InvalidHeader, UnsupportedFormatVersion, TruncatedData, InvalidDeliveryState, InvalidMessageData, TrailingData };
struct MessageEncodeResult {
    MessageEncodeResult(MessageCodecError value = MessageCodecError::None) : error(value) {}
    MessageCodecError error;
    std::vector<std::uint8_t> bytes;
    bool isSuccess() const { return error == MessageCodecError::None; }
};
struct MessageDecodeResult {
    MessageDecodeResult(MessageCodecError value = MessageCodecError::None) : error(value) {}
    MessageCodecError error;
    Message message;
    bool isSuccess() const { return error == MessageCodecError::None; }
};
MessageEncodeResult encodeMessage(const Message& message);
MessageDecodeResult decodeMessage(const std::vector<std::uint8_t>& bytes);
}  // namespace core
}  // namespace smart_heart
