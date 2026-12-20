#pragma once

#include "smart_heart/archive_storage.hpp"

namespace smart_heart {
namespace platform {

// LittleFS-backed bounded archive storage for pre-SD development and recovery.
// The SD adapter will implement the same interface when the card is installed.
class Esp32LittleFsArchiveStorage : public core::IArchiveStorage {
public:
    Esp32LittleFsArchiveStorage();

    core::StorageStatus read(std::vector<std::uint8_t>& data) override;
    core::StorageStatus write(const std::vector<std::uint8_t>& data) override;
    core::StorageStatus clear() override;

private:
    bool ensureMounted();
    bool readPath(const char* path, std::vector<std::uint8_t>& data);

    bool mounted_;
};

}  // namespace platform
}  // namespace smart_heart
