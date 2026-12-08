#include "smart_heart/message_codec.hpp"
#include <cstddef>
#include <limits>
#include <string>
namespace smart_heart {
namespace core {
namespace {
const std::uint8_t kMagic[] = {'S', 'H', 'M', '1'};
const std::uint8_t kFormatVersion = 1;
const std::size_t kHeaderSize = 9;
const std::size_t kMaximumEncodedSize = 9000;
void appendU16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>(v & 0xFF));
}
void appendU32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>(v & 0xFF));
}
void appendString(std::vector<std::uint8_t>& out, const std::string& value) {
    appendU16(out, static_cast<std::uint16_t>(value.size()));
    out.insert(out.end(), value.begin(), value.end());
}
bool readU16(const std::vector<std::uint8_t>& in, std::size_t& pos, std::uint16_t& value) {
    if (pos > in.size() || in.size() - pos < 2) return false;
    value = static_cast<std::uint16_t>((static_cast<std::uint16_t>(in[pos]) << 8) | in[pos + 1]);
    pos += 2;
    return true;
}
bool readU32(const std::vector<std::uint8_t>& in, std::size_t& pos, std::uint32_t& value) {
    if (pos > in.size() || in.size() - pos < 4) return false;
    value = (static_cast<std::uint32_t>(in[pos]) << 24) |
            (static_cast<std::uint32_t>(in[pos + 1]) << 16) |
            (static_cast<std::uint32_t>(in[pos + 2]) << 8) |
            static_cast<std::uint32_t>(in[pos + 3]);
    pos += 4;
    return true;
}
bool readString(const std::vector<std::uint8_t>& in, std::size_t& pos, std::string& value) {
    std::uint16_t length = 0;
    if (!readU16(in, pos, length) || pos > in.size() || in.size() - pos < length) return false;
    value.assign(in.begin() + static_cast<std::ptrdiff_t>(pos),
                 in.begin() + static_cast<std::ptrdiff_t>(pos + length));
    pos += length;
    return true;
}
}  // namespace
MessageEncodeResult encodeMessage(const Message& message) {
    MessageEncodeResult result;
    if (!validateMessage(message).isValid()) {
        result.error = MessageCodecError::InvalidMessage;
        return result;
    }
    const std::size_t maxFieldLength = std::numeric_limits<std::uint16_t>::max();
    if (message.eventId.size() > maxFieldLength ||
        message.deviceId.size() > maxFieldLength ||
        message.messageId.size() > maxFieldLength ||
        message.createdAt.size() > maxFieldLength ||
        message.sender.size() > maxFieldLength ||
        message.content.size() > maxFieldLength) {
        result.error = MessageCodecError::InvalidMessage;
        return result;
    }
    result.bytes.reserve(kHeaderSize + 64 + message.content.size());
    result.bytes.insert(result.bytes.end(), kMagic, kMagic + sizeof(kMagic));
    result.bytes.push_back(kFormatVersion);
    appendU32(result.bytes, static_cast<std::uint32_t>(message.schemaVersion));
    result.bytes.push_back(static_cast<std::uint8_t>(message.delivery));
    appendString(result.bytes, message.eventId);
    appendString(result.bytes, message.deviceId);
    appendString(result.bytes, message.messageId);
    appendString(result.bytes, message.createdAt);
    appendString(result.bytes, message.sender);
    appendString(result.bytes, message.content);
    if (result.bytes.size() > kMaximumEncodedSize) {
        result.bytes.clear();
        result.error = MessageCodecError::InvalidMessage;
    }
    return result;
}
MessageDecodeResult decodeMessage(const std::vector<std::uint8_t>& bytes) {
    MessageDecodeResult result;
    if (bytes.size() < kHeaderSize) {
        result.error = MessageCodecError::TruncatedData;
        return result;
    }
    if (bytes.size() > kMaximumEncodedSize) {
        result.error = MessageCodecError::InvalidMessageData;
        return result;
    }
    for (std::size_t i = 0; i < sizeof(kMagic); ++i) {
        if (bytes[i] != kMagic[i]) {
            result.error = MessageCodecError::InvalidHeader;
            return result;
        }
    }
    if (bytes[4] != kFormatVersion) {
        result.error = MessageCodecError::UnsupportedFormatVersion;
        return result;
    }
    std::size_t offset = 5;
    std::uint32_t schemaVersion = 0;
    if (!readU32(bytes, offset, schemaVersion) || offset >= bytes.size()) {
        result.error = MessageCodecError::TruncatedData;
        return result;
    }
    if (schemaVersion > std::numeric_limits<unsigned int>::max()) {
        result.error = MessageCodecError::InvalidMessageData;
        return result;
    }
    result.message.schemaVersion = static_cast<unsigned int>(schemaVersion);
    const std::uint8_t delivery = bytes[offset++];
    if (delivery > static_cast<std::uint8_t>(DeliveryState::Read)) {
        result.error = MessageCodecError::InvalidDeliveryState;
        return result;
    }
    result.message.delivery = static_cast<DeliveryState>(delivery);
    if (!readString(bytes, offset, result.message.eventId) ||
        !readString(bytes, offset, result.message.deviceId) ||
        !readString(bytes, offset, result.message.messageId) ||
        !readString(bytes, offset, result.message.createdAt) ||
        !readString(bytes, offset, result.message.sender) ||
        !readString(bytes, offset, result.message.content)) {
        result.error = MessageCodecError::TruncatedData;
        return result;
    }
    if (offset != bytes.size()) {
        result.error = MessageCodecError::TrailingData;
        return result;
    }
    if (!validateMessage(result.message).isValid()) {
        result.error = MessageCodecError::InvalidMessageData;
        return result;
    }
    return result;
}
}  // namespace core
}  // namespace smart_heart
