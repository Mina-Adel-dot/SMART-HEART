#include "smart_heart/archive_codec.hpp"
#include <cassert>
#include <cstdint>
#include <string>
#include <vector>
using namespace smart_heart::core;
namespace {
Message makeMessage(const std::string& eventId, const std::string& messageId,
                    const std::string& content) {
    Message message;
    message.eventId = eventId;
    message.deviceId = "smart-heart-01";
    message.messageId = messageId;
    message.createdAt = "2026-12-08T12:30:00Z";
    message.sender = "Mina";
    message.content = content;
    return message;
}
}
int main() {
    const Message first = makeMessage(
        "123e4567-e89b-12d3-a456-426614174000",
        "123e4567-e89b-12d3-a456-426614174001", "First ❤️");
    const Message second = makeMessage(
        "123e4567-e89b-12d3-a456-426614174002",
        "123e4567-e89b-12d3-a456-426614174003", "Second message");
    MessageArchive archive;
    assert(archive.insert(first) == ArchiveInsertResult::Inserted);
    assert(archive.insert(second) == ArchiveInsertResult::Inserted);
    assert(archive.markDelivered(first.messageId));
    assert(archive.markRead(first.messageId));
    const ArchiveEncodeResult encoded = encodeArchive(archive);
    assert(encoded.isSuccess());
    assert(encoded.bytes.size() <= kMaximumArchiveEncodedBytes);
    assert(kMaximumArchivePayloadBytes + kArchiveHeaderBytes ==
           kMaximumArchiveEncodedBytes);
    const ArchiveDecodeResult decoded = decodeArchive(encoded.bytes);
    assert(decoded.isSuccess());
    assert(decoded.archive.size() == 2);
    assert(decoded.archive.at(0)->messageId == first.messageId);
    assert(decoded.archive.at(0)->content == first.content);
    assert(decoded.archive.at(0)->delivery == DeliveryState::Read);
    assert(decoded.archive.at(1)->messageId == second.messageId);
    assert(decoded.archive.at(1)->delivery == DeliveryState::Pending);
    assert(decodeArchive(encoded.bytes, 1).error == ArchiveCodecError::CapacityTooSmall);
    const std::vector<std::uint8_t> oversized(kMaximumArchiveEncodedBytes + 1, 0);
    assert(decodeArchive(oversized).error == ArchiveCodecError::InvalidArchive);
    std::vector<std::uint8_t> truncated(encoded.bytes.begin(), encoded.bytes.end() - 1);
    assert(decodeArchive(truncated).error == ArchiveCodecError::TruncatedData);
    std::vector<std::uint8_t> corrupted = encoded.bytes;
    corrupted.back() ^= 0x01;
    assert(decodeArchive(corrupted).error == ArchiveCodecError::InvalidChecksum);
    std::vector<std::uint8_t> badHeader = encoded.bytes;
    badHeader[0] = 'X';
    assert(decodeArchive(badHeader).error == ArchiveCodecError::InvalidHeader);
    std::vector<std::uint8_t> badVersion = encoded.bytes;
    badVersion[4] = 2;
    assert(decodeArchive(badVersion).error == ArchiveCodecError::UnsupportedFormatVersion);

    // The largest permitted per-message UTF-8 content can exceed the archive
    // storage budget well before the 20-record count limit is reached.
    const std::string maximumUtf8Content = []() {
        std::string value;
        for (std::size_t i = 0; i < 2000; ++i) value += "\xF0\x9F\x92\x96";
        return value;
    }();
    MessageArchive overBudget;
    for (unsigned int i = 0; i < 9; ++i) {
        std::string eventId = "123e4567-e89b-12d3-a456-426614174000";
        std::string messageId = "123e4567-e89b-12d3-a456-426614174100";
        const char suffix = "0123456789abcdef"[i];
        eventId[35] = suffix;
        messageId[35] = suffix;
        assert(overBudget.insert(makeMessage(eventId, messageId, maximumUtf8Content)) ==
               ArchiveInsertResult::Inserted);
    }
    assert(encodeArchive(overBudget).error == ArchiveCodecError::InvalidArchive);
    return 0;
}
