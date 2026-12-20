#include "smart_heart/esp32_preferences_outbox_storage.hpp"

namespace smart_heart {
namespace platform {
namespace {

const char* kNamespace = "shoutbox";
const char* kKey = "queue";
const std::size_t kMaximumOutboxBytes = 8192;

}  // namespace

Esp32PreferencesOutboxStorage::Esp32PreferencesOutboxStorage() {}

core::StorageStatus Esp32PreferencesOutboxStorage::read(
    std::vector<std::uint8_t>& data) {
    if (!preferences_.begin(kNamespace, true)) return core::StorageStatus::IoError;
    const std::size_t length = preferences_.getBytesLength(kKey);
    if (length == 0) {
        preferences_.end();
        return core::StorageStatus::NotFound;
    }
    if (length > kMaximumOutboxBytes) {
        preferences_.end();
        return core::StorageStatus::IoError;
    }

    std::vector<std::uint8_t> candidate(length);
    const std::size_t read = preferences_.getBytes(kKey, candidate.data(), length);
    preferences_.end();
    if (read != length) return core::StorageStatus::IoError;
    data.swap(candidate);
    return core::StorageStatus::Ok;
}

core::StorageStatus Esp32PreferencesOutboxStorage::write(
    const std::vector<std::uint8_t>& data) {
    if (data.empty() || data.size() > kMaximumOutboxBytes) {
        return core::StorageStatus::IoError;
    }
    if (!preferences_.begin(kNamespace, false)) return core::StorageStatus::IoError;
    const std::size_t written = preferences_.putBytes(kKey, data.data(), data.size());
    if (written != data.size()) {
        preferences_.end();
        return core::StorageStatus::IoError;
    }

    std::vector<std::uint8_t> verify(data.size());
    const std::size_t read = preferences_.getBytes(kKey, verify.data(), verify.size());
    preferences_.end();
    return read == data.size() && verify == data
        ? core::StorageStatus::Ok : core::StorageStatus::IoError;
}

core::StorageStatus Esp32PreferencesOutboxStorage::clear() {
    if (!preferences_.begin(kNamespace, false)) return core::StorageStatus::IoError;
    const bool exists = preferences_.isKey(kKey);
    const bool removed = !exists || preferences_.remove(kKey);
    preferences_.end();
    return removed ? core::StorageStatus::Ok : core::StorageStatus::IoError;
}

}  // namespace platform
}  // namespace smart_heart
