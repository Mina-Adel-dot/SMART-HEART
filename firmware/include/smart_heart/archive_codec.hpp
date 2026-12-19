#pragma once
#include "smart_heart/message_archive.hpp"
#include <cstdint>
#include <vector>
namespace smart_heart {
namespace core {
enum class ArchiveCodecError {
    None,
    TooManyMessages,
    InvalidArchive,
    InvalidHeader,
    UnsupportedFormatVersion,
    TruncatedData,
    InvalidChecksum,
    InvalidMessageRecord,
    CapacityTooSmall
};
struct ArchiveEncodeResult {
    ArchiveEncodeResult(ArchiveCodecError value = ArchiveCodecError::None) : error(value) {}
    ArchiveCodecError error;
    std::vector<std::uint8_t> bytes;
    bool isSuccess() const { return error == ArchiveCodecError::None; }
};
struct ArchiveDecodeResult {
    ArchiveDecodeResult(ArchiveCodecError value = ArchiveCodecError::None) : error(value) {}
    ArchiveCodecError error;
    MessageArchive archive;
    bool isSuccess() const { return error == ArchiveCodecError::None; }
};
constexpr std::size_t kMaximumPersistedMessages = kDefaultMessageArchiveCapacity;
ArchiveEncodeResult encodeArchive(const MessageArchive& archive);
ArchiveDecodeResult decodeArchive(
    const std::vector<std::uint8_t>& bytes,
    std::size_t capacity = kDefaultMessageArchiveCapacity);
}  // namespace core
}  // namespace smart_heart
