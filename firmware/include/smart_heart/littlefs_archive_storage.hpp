#pragma once

#include "smart_heart/archive_storage.hpp"

#include <LittleFS.h>

namespace smart_heart {
namespace platform {

// Two-slot, checksummed archive storage for the ESP32 Arduino LittleFS port.
// Call begin() before passing this adapter to PersistentMessageStore.
class LittleFsArchiveStorage : public core::IArchiveStorage {
public:
    LittleFsArchiveStorage();

    // Mounts the existing "spiffs" partition without formatting it on failure.
    bool begin();

    core::StorageStatus read(std::vector<std::uint8_t>& data) override;
    core::StorageStatus write(const std::vector<std::uint8_t>& data) override;
    core::StorageStatus clear() override;

private:
    fs::FS& filesystem_;
    bool mounted_;
};

}  // namespace platform
}  // namespace smart_heart
