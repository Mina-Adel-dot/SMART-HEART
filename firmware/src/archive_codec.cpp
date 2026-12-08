#include "smart_heart/archive_codec.hpp"
#include "smart_heart/message_codec.hpp"
#include <cstddef>
#include <cstdint>
namespace smart_heart {
namespace core {
namespace {
const std::uint8_t kMagic[] = {'S', 'H', 'A', 'R'};
const std::uint8_t kFormatVersion = 1;
const std::size_t kHeaderSize = 15;
const std::size_t kMaximumArchiveSize = 180000;
void appendU16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
}
void appendU32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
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
std::uint32_t crc32(const std::vector<std::uint8_t>& data, std::size_t start) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (std::size_t i = start; i < data.size(); ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }
    return ~crc;
}
}  // namespace
ArchiveEncodeResult encodeArchive(const MessageArchive& archive) {
    ArchiveEncodeResult result;
    if (archive.size() > kMaximumPersistedMessages) {
        result.error = ArchiveCodecError::TooManyMessages;
        return result;
    }
    std::vector<std::uint8_t> payload;
    for (std::size_t i = 0; i < archive.size(); ++i) {
        const Message* message = archive.at(i);
        if (message == nullptr) {
            result.error = ArchiveCodecError::InvalidArchive;
            return result;
        }
        const MessageEncodeResult encoded = encodeMessage(*message);
        if (!encoded.isSuccess()) {
            result.error = ArchiveCodecError::InvalidArchive;
            return result;
        }
        if (payload.size() > kMaximumArchiveSize - 4 ||
            encoded.bytes.size() > kMaximumArchiveSize - payload.size() - 4) {
            result.error = ArchiveCodecError::InvalidArchive;
            return result;
        }
        appendU32(payload, static_cast<std::uint32_t>(encoded.bytes.size()));
        payload.insert(payload.end(), encoded.bytes.begin(), encoded.bytes.end());
    }
    result.bytes.insert(result.bytes.end(), kMagic, kMagic + sizeof(kMagic));
    result.bytes.push_back(kFormatVersion);
    appendU16(result.bytes, static_cast<std::uint16_t>(archive.size()));
    appendU32(result.bytes, static_cast<std::uint32_t>(payload.size()));
    appendU32(result.bytes, crc32(payload, 0));
    result.bytes.insert(result.bytes.end(), payload.begin(), payload.end());
    return result;
}
ArchiveDecodeResult decodeArchive(const std::vector<std::uint8_t>& bytes, std::size_t capacity) {
    ArchiveDecodeResult result;
    if (bytes.size() < kHeaderSize) {
        result.error = ArchiveCodecError::TruncatedData;
        return result;
    }
    if (bytes.size() > kMaximumArchiveSize + kHeaderSize) {
        result.error = ArchiveCodecError::InvalidArchive;
        return result;
    }
    for (std::size_t i = 0; i < sizeof(kMagic); ++i) {
        if (bytes[i] != kMagic[i]) {
            result.error = ArchiveCodecError::InvalidHeader;
            return result;
        }
    }
    if (bytes[4] != kFormatVersion) {
        result.error = ArchiveCodecError::UnsupportedFormatVersion;
        return result;
    }
    std::size_t offset = 5;
    std::uint16_t count = 0;
    std::uint32_t payloadSize = 0;
    std::uint32_t expectedCrc = 0;
    if (!readU16(bytes, offset, count) ||
        !readU32(bytes, offset, payloadSize) ||
        !readU32(bytes, offset, expectedCrc)) {
        result.error = ArchiveCodecError::TruncatedData;
        return result;
    }
    if (count > kMaximumPersistedMessages) {
        result.error = ArchiveCodecError::TooManyMessages;
        return result;
    }
    if (payloadSize != bytes.size() - kHeaderSize) {
        result.error = ArchiveCodecError::TruncatedData;
        return result;
    }
    if (crc32(bytes, kHeaderSize) != expectedCrc) {
        result.error = ArchiveCodecError::InvalidChecksum;
        return result;
    }
    if (capacity < count) {
        result.error = ArchiveCodecError::CapacityTooSmall;
        return result;
    }
    result.archive = MessageArchive(capacity);
    for (std::size_t i = 0; i < count; ++i) {
        std::uint32_t recordSize = 0;
        if (!readU32(bytes, offset, recordSize) ||
            offset > bytes.size() || bytes.size() - offset < recordSize) {
            result.error = ArchiveCodecError::TruncatedData;
            return result;
        }
        std::vector<std::uint8_t> record(
            bytes.begin() + static_cast<std::ptrdiff_t>(offset),
            bytes.begin() + static_cast<std::ptrdiff_t>(offset + recordSize));
        offset += recordSize;
        const MessageDecodeResult decoded = decodeMessage(record);
        if (!decoded.isSuccess() ||
            result.archive.insert(decoded.message) != ArchiveInsertResult::Inserted) {
            result.error = ArchiveCodecError::InvalidMessageRecord;
            return result;
        }
    }
    if (offset != bytes.size()) {
        result.error = ArchiveCodecError::InvalidArchive;
        return result;
    }
    return result;
}
}  // namespace core
}  // namespace smart_heart
