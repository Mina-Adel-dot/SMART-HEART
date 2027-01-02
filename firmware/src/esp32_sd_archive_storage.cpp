#include "smart_heart/esp32_sd_archive_storage.hpp"
#include "smart_heart/esp32_fs_dual_slot_archive.hpp"

namespace smart_heart {
namespace platform {
namespace {

constexpr int kChipSelect = 5;
constexpr int kMosi = 23;
constexpr int kMiso = 19;
constexpr int kClock = 18;
constexpr std::uint32_t kSpiFrequencyHz = 4000000;
constexpr char kDirectory[] = "/smart-heart";

const DualSlotArchiveLayout kSdLayout = {
    {'S', 'H', 'S', 'D'},
    "/smart-heart/archive.a",
    "/smart-heart/archive.b",
    "/smart-heart/archive.tmp"
};

}  // namespace

Esp32SdArchiveStorage::Esp32SdArchiveStorage()
    : filesystem_(SD), spi_(VSPI), mounted_(false) {}

bool Esp32SdArchiveStorage::begin() {
    if (mounted_) return true;

    // Dedicated VSPI keeps the microSD bus separate from the display/touch HSPI.
    spi_.begin(kClock, kMiso, kMosi, kChipSelect);
    // format_if_empty=false is mandatory: never format a user's card on boot.
    mounted_ = SD.begin(kChipSelect, spi_, kSpiFrequencyHz, "/sd", 5, false);
    if (!mounted_) {
        spi_.end();
        return false;
    }

    if (!filesystem_.exists(kDirectory) && !filesystem_.mkdir(kDirectory)) {
        SD.end();
        spi_.end();
        mounted_ = false;
        return false;
    }
    return true;
}

core::StorageStatus Esp32SdArchiveStorage::read(
    std::vector<std::uint8_t>& data) {
    if (!mounted_) return core::StorageStatus::IoError;
    return readDualSlotArchive(filesystem_, kSdLayout, data);
}

core::StorageStatus Esp32SdArchiveStorage::write(
    const std::vector<std::uint8_t>& data) {
    if (!mounted_) return core::StorageStatus::IoError;
    return writeDualSlotArchive(filesystem_, kSdLayout, data);
}

core::StorageStatus Esp32SdArchiveStorage::clear() {
    if (!mounted_) return core::StorageStatus::IoError;
    return clearDualSlotArchive(filesystem_, kSdLayout);
}

}  // namespace platform
}  // namespace smart_heart
