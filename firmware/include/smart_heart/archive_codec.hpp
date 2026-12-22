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
// The LittleFS adapter accepts at most 64 KiB for the complete encoded SHAR
// archive, including this 15-byte header. Keep the payload limit below that
// complete-record ceiling; over-budget archives are rejected without eviction.
constexpr std::size_t kArchiveHeaderBytes = 15U;
constexpr std::size_t kMaximumArchiveEncodedBytes = 64U * 1024U;
constexpr std::size_t kMaximumArchivePayloadBytes =
    kMaximumArchiveEncodedBytes - kArchiveHeaderBytes;
ArchiveEncodeResult encodeArchive(const MessageArchive& archive);
ArchiveDecodeResult decodeArchive(
    const std::vector<std::uint8_t>& bytes,
    std::size_t capacity = kDefaultMessageArchiveCapacity);
}  // namespace core
}  // namespace smart_heart
