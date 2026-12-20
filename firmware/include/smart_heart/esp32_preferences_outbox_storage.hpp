#pragma once

#include "smart_heart/archive_storage.hpp"

#include <Preferences.h>

namespace smart_heart {
namespace platform {

// Dedicated NVS blob for the small bounded quick-action retry queue.
// Do not use this adapter for the long-term message archive; that is SD-backed.
class Esp32PreferencesOutboxStorage : public core::IArchiveStorage {
public:
    Esp32PreferencesOutboxStorage();

    core::StorageStatus read(std::vector<std::uint8_t>& data) override;
    core::StorageStatus write(const std::vector<std::uint8_t>& data) override;
    core::StorageStatus clear() override;

private:
    Preferences preferences_;
};

}  // namespace platform
}  // namespace smart_heart
