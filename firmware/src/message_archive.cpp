#include "smart_heart/message_archive.hpp"

#include <algorithm>

namespace smart_heart {
namespace core {
namespace {

bool hasSameIdentity(const Message& stored, const Message& incoming) {
    return stored.eventId == incoming.eventId ||
           stored.messageId == incoming.messageId;
}

bool hasSamePayload(const Message& stored, const Message& incoming) {
    return stored.schemaVersion == incoming.schemaVersion &&
           stored.eventId == incoming.eventId &&
           stored.deviceId == incoming.deviceId &&
           stored.messageId == incoming.messageId &&
           stored.createdAt == incoming.createdAt &&
           stored.sender == incoming.sender &&
           stored.content == incoming.content;
}

}  // namespace

MessageArchive::MessageArchive(std::size_t capacity)
    : capacity_(capacity == 0 ? 1 : capacity) {
    messages_.reserve(capacity_);
}

ArchiveInsertResult MessageArchive::insert(const Message& message) {
    if (!validateMessage(message).isValid()) {
        return ArchiveInsertResult::InvalidMessage;
    }

    const auto existing = std::find_if(
        messages_.begin(), messages_.end(),
        [&message](const Message& stored) {
            return hasSameIdentity(stored, message);
        });

    if (existing != messages_.end()) {
        return hasSamePayload(*existing, message)
            ? ArchiveInsertResult::Duplicate
            : ArchiveInsertResult::IdentityConflict;
    }

    if (messages_.size() >= capacity_) {
        return ArchiveInsertResult::Full;
    }

    messages_.push_back(message);
    return ArchiveInsertResult::Inserted;
}

bool MessageArchive::markDelivered(const std::string& messageId) {
    const std::size_t index = findIndexByMessageId(messageId);
    if (index == messages_.size()) return false;

    Message& message = messages_[index];
    if (message.delivery == DeliveryState::Pending) {
        message.delivery = DeliveryState::Delivered;
    }
    return true;
}

bool MessageArchive::markRead(const std::string& messageId) {
    const std::size_t index = findIndexByMessageId(messageId);
    if (index == messages_.size()) return false;

    Message& message = messages_[index];
    if (message.delivery == DeliveryState::Pending) return false;
    message.delivery = DeliveryState::Read;
    return true;
}

std::size_t MessageArchive::size() const {
    return messages_.size();
}

std::size_t MessageArchive::capacity() const {
    return capacity_;
}

const Message* MessageArchive::at(std::size_t index) const {
    return index < messages_.size() ? &messages_[index] : nullptr;
}

const Message* MessageArchive::findByMessageId(const std::string& messageId) const {
    const std::size_t index = findIndexByMessageId(messageId);
    return index < messages_.size() ? &messages_[index] : nullptr;
}

std::size_t MessageArchive::findIndexByMessageId(const std::string& messageId) const {
    for (std::size_t i = 0; i < messages_.size(); ++i) {
        if (messages_[i].messageId == messageId) return i;
    }
    return messages_.size();
}

}  // namespace core
}  // namespace smart_heart
