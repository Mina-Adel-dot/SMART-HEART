#pragma once

#include "smart_heart/message.hpp"

#include <cstddef>
#include <vector>

namespace smart_heart {
namespace core {

constexpr std::size_t kDefaultMessageArchiveCapacity = 20;

enum class ArchiveInsertResult {
    Inserted,
    Duplicate,
    IdentityConflict,
    Full,
    InvalidMessage
};

class MessageArchive {
public:
    explicit MessageArchive(std::size_t capacity = kDefaultMessageArchiveCapacity);

    ArchiveInsertResult insert(const Message& message);
    bool markDelivered(const std::string& messageId);
    bool markRead(const std::string& messageId);

    std::size_t size() const;
    std::size_t capacity() const;
    const Message* at(std::size_t index) const;
    const Message* findByMessageId(const std::string& messageId) const;

private:
    std::size_t findIndexByMessageId(const std::string& messageId) const;

    std::size_t capacity_;
    std::vector<Message> messages_;
};

}  // namespace core
}  // namespace smart_heart
