#pragma once

#include "smart_heart/archive_codec.hpp"
#include "smart_heart/archive_storage.hpp"
#include "smart_heart/incoming_message_handler.hpp"

#include <cstddef>

namespace smart_heart {
namespace core {

enum class PersistentMessageStoreState {
    NotInitialized,
    Ready,
    RecoveryRequired,
    StorageFailure
};

// Commits a complete archive snapshot before exposing a newly accepted message.
// The supplied IArchiveStorage implementation must honor its atomic-write contract.
class PersistentMessageStore : public IIncomingMessageStore {
public:
    explicit PersistentMessageStore(
        IArchiveStorage& storage,
        std::size_t capacity = kDefaultMessageArchiveCapacity);

    PersistentMessageStoreState initialize();

    bool persistIdempotently(const Message& message) override;
    MessagePersistOutcome persistWithOutcome(const Message& message) override;
    bool markDelivered(const std::string& messageId);
    bool markRead(const std::string& messageId);

    PersistentMessageStoreState state() const;
    const MessageArchive& archive() const;

private:
    bool commit(const MessageArchive& candidate);

    IArchiveStorage& storage_;
    std::size_t capacity_;
    MessageArchive archive_;
    PersistentMessageStoreState state_;
};

}  // namespace core
}  // namespace smart_heart
