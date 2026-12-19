#pragma once

#include "smart_heart/archive_storage.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace smart_heart {
namespace core {

constexpr std::size_t kMaximumPendingQuickActions = 20;
constexpr unsigned int kQuickActionCatalogVersion = 1;

struct QuickActionEvent {
    std::string eventId;
    std::string deviceId;
    std::string quickActionId;
    unsigned int catalogVersion = kQuickActionCatalogVersion;
    std::string createdAt;
};

enum class QuickActionQueueStatus {
    Ok,
    Duplicate,
    Full,
    InvalidEvent,
    NotLoaded,
    StorageError,
    CorruptData
};

// A bounded, storage-backed retry queue. Use a dedicated IArchiveStorage
// instance/path for this queue; writes must be atomic per the storage contract.
class QuickActionQueue {
public:
    explicit QuickActionQueue(
        IArchiveStorage& storage,
        std::size_t capacity = kMaximumPendingQuickActions);

    QuickActionQueueStatus load();
    QuickActionQueueStatus enqueue(const QuickActionEvent& event);
    QuickActionQueueStatus acknowledge(const std::string& eventId);

    bool peek(QuickActionEvent& event) const;
    std::size_t size() const;
    std::size_t capacity() const;
    bool isLoaded() const;

private:
    QuickActionQueueStatus persist();

    IArchiveStorage& storage_;
    std::size_t capacity_;
    bool loaded_;
    std::vector<QuickActionEvent> events_;
};

bool isValidQuickActionEvent(const QuickActionEvent& event);
bool encodeQuickActionFrame(const QuickActionEvent& event, std::string& output);

}  // namespace core
}  // namespace smart_heart
