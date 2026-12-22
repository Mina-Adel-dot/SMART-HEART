#pragma once

#include "smart_heart/archive_storage.hpp"

#include <SD.h>
#include <SPI.h>

namespace smart_heart {
namespace platform {

// Dedicated VSPI microSD archive adapter for the ESP32-2432S024R.
// Uses the physically probed slot pins (CS=5, MOSI=23, MISO=19, SCK=18).
// Mounting never formats the card. The adapter is not selected by main.cpp
// until physical coexistence/recovery tests pass.
class Esp32SdArchiveStorage : public core::IArchiveStorage {
public:
    Esp32SdArchiveStorage();

    // Mounts an existing FAT volume only; creates the app directory if absent.
    bool begin();

    core::StorageStatus read(std::vector<std::uint8_t>& data) override;
    core::StorageStatus write(const std::vector<std::uint8_t>& data) override;
    core::StorageStatus clear() override;

private:
    fs::FS& filesystem_;
    SPIClass spi_;
    bool mounted_;
};

}  // namespace platform
}  // namespace smart_heart
