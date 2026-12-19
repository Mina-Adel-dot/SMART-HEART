#include "smart_heart/message_archive.hpp"

#include <cassert>
#include <string>

using smart_heart::core::ArchiveInsertResult;
using smart_heart::core::DeliveryState;
using smart_heart::core::Message;
using smart_heart::core::MessageArchive;

static Message makeMessage(const std::string& eventId,
                           const std::string& messageId,
                           const std::string& content) {
    Message message;
    message.eventId = eventId;
    message.deviceId = "demo-heart_01";
    message.messageId = messageId;
    message.createdAt = "2026-12-08T12:00:00.000Z";
    message.sender = "Web App";
    message.content = content;
    return message;
}

int main() {
    const Message first = makeMessage(
        "123e4567-e89b-12d3-a456-426614174000",
        "123e4567-e89b-12d3-a456-426614174001",
        "First message");
    const Message second = makeMessage(
        "123e4567-e89b-12d3-a456-426614174002",
        "123e4567-e89b-12d3-a456-426614174003",
        "Second message");
    const Message third = makeMessage(
        "123e4567-e89b-12d3-a456-426614174004",
        "123e4567-e89b-12d3-a456-426614174005",
        "Third message");

    MessageArchive archive(2);
    assert(archive.capacity() == 2);
    assert(archive.insert(first) == ArchiveInsertResult::Inserted);
    assert(archive.insert(second) == ArchiveInsertResult::Inserted);
    assert(archive.size() == 2);

    assert(archive.insert(second) == ArchiveInsertResult::Duplicate);

    Message duplicateEvent = second;
    duplicateEvent.messageId = "123e4567-e89b-12d3-a456-426614174006";
    assert(archive.insert(duplicateEvent) == ArchiveInsertResult::IdentityConflict);

    Message duplicateMessage = third;
    duplicateMessage.messageId = second.messageId;
    assert(archive.insert(duplicateMessage) == ArchiveInsertResult::IdentityConflict);

    Message changedPayload = second;
    changedPayload.content = "Different content with the same IDs";
    assert(archive.insert(changedPayload) == ArchiveInsertResult::IdentityConflict);

    assert(archive.markRead(first.messageId) == false);
    assert(archive.markDelivered(first.messageId));
    assert(archive.markDelivered(first.messageId));
    assert(archive.markRead(first.messageId));
    assert(archive.markRead(first.messageId));
    assert(archive.findByMessageId(first.messageId)->delivery == DeliveryState::Read);

    // A replay of an already stored message is still a duplicate after local state changes.
    assert(archive.insert(first) == ArchiveInsertResult::Duplicate);

    // A full archive rejects new messages without deleting existing memories.
    assert(archive.insert(third) == ArchiveInsertResult::Full);
    assert(archive.size() == 2);
    assert(archive.at(0)->messageId == first.messageId);
    assert(archive.at(1)->messageId == second.messageId);
    assert(archive.findByMessageId(first.messageId) != nullptr);
    assert(archive.at(2) == nullptr);

    Message invalid = makeMessage(
        "123e4567-e89b-12d3-a456-426614174006",
        "123e4567-e89b-12d3-a456-426614174007",
        "");
    assert(archive.insert(invalid) == ArchiveInsertResult::InvalidMessage);
    assert(!archive.markDelivered("missing-message-id"));
    assert(!archive.markRead("missing-message-id"));

    MessageArchive zeroCapacity(0);
    assert(zeroCapacity.capacity() == 1);
    assert(zeroCapacity.insert(first) == ArchiveInsertResult::Inserted);
    assert(zeroCapacity.insert(second) == ArchiveInsertResult::Full);
    assert(zeroCapacity.size() == 1);
    assert(zeroCapacity.at(0)->messageId == first.messageId);

    return 0;
}
