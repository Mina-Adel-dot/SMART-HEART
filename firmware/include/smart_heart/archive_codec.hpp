#pragma once
#include "smart_heart/message_archive.hpp"
#include <cstddef>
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
// Keep the codec's payload ceiling aligned with the current LittleFS adapter.
// This is a conservative storage contract, not a guarantee that all 20 maximum-
// length messages fit; an over-budget archive is rejected without eviction.
constexpr std::size_t kMaximumArchivePayloadBytes = 64U * 1024U;
ArchiveEncodeResult encodeArchive(const MessageArchive& archive);
ArchiveDecodeResult decodeArchive(
    const std::vector<std::uint8_t>& bytes,
    std::size_t capacity = kDefaultMessageArchiveCapacity);
}  // namespace core
}  // namespace smart_heart
