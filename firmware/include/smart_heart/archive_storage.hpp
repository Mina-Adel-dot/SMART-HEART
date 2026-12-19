#pragma once

#include <cstdint>
#include <vector>

namespace smart_heart {
namespace core {

enum class StorageStatus {
    Ok,
    NotFound,
    IoError
};

// Platform-independent contract for persistent archive byte storage.
// Implementations must replace stored data atomically: a failed write must
// leave the previously committed archive readable.
class IArchiveStorage {
public:
    virtual ~IArchiveStorage() {}

    virtual StorageStatus read(std::vector<std::uint8_t>& data) = 0;
    virtual StorageStatus write(const std::vector<std::uint8_t>& data) = 0;

    // Clearing an already-empty store is considered successful.
    virtual StorageStatus clear() = 0;
};

}  // namespace core
}  // namespace smart_heart
