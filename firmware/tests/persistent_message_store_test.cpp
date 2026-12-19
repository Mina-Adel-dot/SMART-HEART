#include "smart_heart/persistent_message_store.hpp"

#include <cassert>
#include <cstdint>
#include <vector>

using namespace smart_heart::core;

class MemoryArchiveStorage : public IArchiveStorage {
public:
    StorageStatus read(std::vector<std::uint8_t>& output) override {
        if (readFailure) return StorageStatus::IoError;
        if (!exists) return StorageStatus::NotFound;
        output = bytes;
        return StorageStatus::Ok;
    }

    StorageStatus write(const std::vector<std::uint8_t>& input) override {
        if (writeFailure) return StorageStatus::IoError;
        bytes = input;
        exists = true;
        ++writeCount;
        return StorageStatus::Ok;
    }

    StorageStatus clear() override {
        bytes.clear();
        exists = false;
        return StorageStatus::Ok;
    }

    bool exists = false;
    bool readFailure = false;
    bool writeFailure = false;
    int writeCount = 0;
    std::vector<std::uint8_t> bytes;
};

static Message makeMessage(const char* eventId, const char* messageId, const char* content) {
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
        "Persist this memory");
    const Message second = makeMessage(
        "123e4567-e89b-12d3-a456-426614174002",
        "123e4567-e89b-12d3-a456-426614174003",
        "Second memory");

    MemoryArchiveStorage storage;
    PersistentMessageStore store(storage, 2);
    assert(store.state() == PersistentMessageStoreState::NotInitialized);
    assert(store.initialize() == PersistentMessageStoreState::Ready);
    assert(store.archive().size() == 0);

    // No ACK-eligible success until the archive snapshot has been committed.
    storage.writeFailure = true;
    assert(!store.persistIdempotently(first));
    assert(store.archive().size() == 0);
    assert(!storage.exists);

    storage.writeFailure = false;
    assert(store.persistIdempotently(first));
    assert(store.archive().size() == 1);
    assert(storage.exists);
    assert(storage.writeCount == 1);

    // Exact replay is idempotent and does not rewrite flash.
    assert(store.persistIdempotently(first));
    assert(storage.writeCount == 1);

    // Same identity with changed content is rejected.
    Message conflict = first;
    conflict.content = "Conflicting content";
    assert(!store.persistIdempotently(conflict));
    assert(storage.writeCount == 1);

    // State changes are persisted as part of the same archive snapshot.
    assert(store.markDelivered(first.messageId));
    assert(store.archive().findByMessageId(first.messageId)->delivery == DeliveryState::Delivered);
    assert(store.markRead(first.messageId));
    assert(store.archive().findByMessageId(first.messageId)->delivery == DeliveryState::Read);
    assert(store.writeCount == 3);

    // A failed state update does not mutate the committed in-memory archive.
    storage.writeFailure = true;
    assert(!store.markDelivered(second.messageId));
    assert(store.archive().size() == 1);
    assert(store.archive().findByMessageId(first.messageId)->delivery == DeliveryState::Read);
    storage.writeFailure = false;

    // Capacity exhaustion rejects new data without evicting an old memory.
    assert(store.persistIdempotently(second));
    const std::vector<std::uint8_t> committedBytes = storage.bytes;
    const Message third = makeMessage(
        "123e4567-e89b-12d3-a456-426614174004",
        "123e4567-e89b-12d3-a456-426614174005",
        "Third memory");
    assert(!store.persistIdempotently(third));
    assert(store.archive().size() == 2);
    assert(storage.bytes == committedBytes);

    // A fresh instance restores the committed archive and read state.
    PersistentMessageStore restored(storage, 2);
    assert(restored.initialize() == PersistentMessageStoreState::Ready);
    assert(restored.archive().size() == 2);
    assert(restored.archive().findByMessageId(first.messageId)->delivery == DeliveryState::Read);
    assert(restored.persistIdempotently(first));

    // Corrupt archives require explicit recovery and are never overwritten.
    MemoryArchiveStorage corruptStorage;
    corruptStorage.exists = true;
    corruptStorage.bytes = {0x00, 0x01, 0x02, 0x03};
    const std::vector<std::uint8_t> originalCorruptBytes = corruptStorage.bytes;
    PersistentMessageStore corruptStore(corruptStorage);
    assert(corruptStore.initialize() == PersistentMessageStoreState::RecoveryRequired);
    assert(!corruptStore.persistIdempotently(first));
    assert(corruptStorage.bytes == originalCorruptBytes);
    assert(corruptStorage.writeCount == 0);

    // Storage read failures fail closed.
    MemoryArchiveStorage failedReadStorage;
    failedReadStorage.readFailure = true;
    PersistentMessageStore failedReadStore(failedReadStorage);
    assert(failedReadStore.initialize() == PersistentMessageStoreState::StorageFailure);
    assert(!failedReadStore.persistIdempotently(first));

    return 0;
}
