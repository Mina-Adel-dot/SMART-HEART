#include "smart_heart/persistent_message_store.hpp"

namespace smart_heart {
namespace core {

PersistentMessageStore::PersistentMessageStore(
    IArchiveStorage& storage,
    std::size_t capacity)
    : storage_(storage),
      capacity_(capacity == 0 ? 1 : capacity),
      archive_(capacity_),
      state_(PersistentMessageStoreState::NotInitialized) {}

PersistentMessageStoreState PersistentMessageStore::initialize() {
    std::vector<std::uint8_t> bytes;
    const StorageStatus readStatus = storage_.read(bytes);

    if (readStatus == StorageStatus::NotFound) {
        archive_ = MessageArchive(capacity_);
        state_ = PersistentMessageStoreState::Ready;
        return state_;
    }

    if (readStatus != StorageStatus::Ok) {
        state_ = PersistentMessageStoreState::StorageFailure;
        return state_;
    }

    const ArchiveDecodeResult decoded = decodeArchive(bytes, capacity_);
    if (!decoded.isSuccess()) {
        // Preserve the original bytes. Never replace an unreadable archive
        // with an empty snapshot during automatic startup recovery.
        state_ = PersistentMessageStoreState::RecoveryRequired;
        return state_;
    }

    archive_ = decoded.archive;
    state_ = PersistentMessageStoreState::Ready;
    return state_;
}

bool PersistentMessageStore::persistIdempotently(const Message& message) {
    return persistWithOutcome(message) != MessagePersistOutcome::Failed;
}

MessagePersistOutcome PersistentMessageStore::persistWithOutcome(const Message& message) {
    if (state_ != PersistentMessageStoreState::Ready) {
        return MessagePersistOutcome::Failed;
    }

    MessageArchive candidate = archive_;
    const ArchiveInsertResult insertResult = candidate.insert(message);

    if (insertResult == ArchiveInsertResult::Duplicate) {
        return MessagePersistOutcome::AlreadyPersisted;
    }
    if (insertResult != ArchiveInsertResult::Inserted) {
        return MessagePersistOutcome::Failed;
    }

    return commit(candidate)
        ? MessagePersistOutcome::NewlyPersisted
        : MessagePersistOutcome::Failed;
}

bool PersistentMessageStore::markDelivered(const std::string& messageId) {
    if (state_ != PersistentMessageStoreState::Ready) return false;

    MessageArchive candidate = archive_;
    if (!candidate.markDelivered(messageId)) return false;

    const Message* before = archive_.findByMessageId(messageId);
    const Message* after = candidate.findByMessageId(messageId);
    if (before != nullptr && after != nullptr &&
        before->delivery == after->delivery) return true;

    return commit(candidate);
}

bool PersistentMessageStore::markRead(const std::string& messageId) {
    if (state_ != PersistentMessageStoreState::Ready) return false;

    MessageArchive candidate = archive_;
    if (!candidate.markRead(messageId)) return false;

    const Message* before = archive_.findByMessageId(messageId);
    const Message* after = candidate.findByMessageId(messageId);
    if (before != nullptr && after != nullptr &&
        before->delivery == after->delivery) return true;

    return commit(candidate);
}

PersistentMessageStoreState PersistentMessageStore::state() const {
    return state_;
}

const MessageArchive& PersistentMessageStore::archive() const {
    return archive_;
}

bool PersistentMessageStore::commit(const MessageArchive& candidate) {
    const ArchiveEncodeResult encoded = encodeArchive(candidate);
    if (!encoded.isSuccess()) return false;

    if (storage_.write(encoded.bytes) != StorageStatus::Ok) {
        // The archive in RAM remains the last committed snapshot. The storage
        // adapter contract guarantees the previous on-disk snapshot survives.
        return false;
    }

    archive_ = candidate;
    return true;
}

}  // namespace core
}  // namespace smart_heart
