#include "smart_heart/littlefs_archive_storage.hpp"
#include "smart_heart/esp32_fs_dual_slot_archive.hpp"

namespace smart_heart {
namespace platform {
namespace {

const DualSlotArchiveLayout kLittleFsLayout = {
    {'S', 'H', 'L', 'S'},
    "/archive.a",
    "/archive.b",
    "/archive.tmp"
};

}  // namespace

LittleFsArchiveStorage::LittleFsArchiveStorage()
    : filesystem_(LittleFS), mounted_(false) {}

bool LittleFsArchiveStorage::begin() {
    // Never format on mount failure: unreadable user data must be preserved.
    mounted_ = LittleFS.begin(false, "/littlefs", 5, "spiffs");
    return mounted_;
}

core::StorageStatus LittleFsArchiveStorage::read(
    std::vector<std::uint8_t>& data) {
    if (!mounted_) return core::StorageStatus::IoError;
    return readDualSlotArchive(filesystem_, kLittleFsLayout, data);
}

core::StorageStatus LittleFsArchiveStorage::write(
    const std::vector<std::uint8_t>& data) {
    if (!mounted_) return core::StorageStatus::IoError;
    return writeDualSlotArchive(filesystem_, kLittleFsLayout, data);
}

core::StorageStatus LittleFsArchiveStorage::clear() {
    if (!mounted_) return core::StorageStatus::IoError;
    return clearDualSlotArchive(filesystem_, kLittleFsLayout);
}

}  // namespace platform
}  // namespace smart_heart
