#include "smart_heart/esp32_littlefs_archive_storage.hpp"

#include <LittleFS.h>

namespace smart_heart {
namespace platform {
namespace {

const char* kArchivePath = "/smart-heart/archive.bin";
const char* kTemporaryPath = "/smart-heart/archive.tmp";
const char* kBackupPath = "/smart-heart/archive.bak";
const std::size_t kMaximumArchiveBytes = 180015;

bool removeIfPresent(const char* path) {
    return !LittleFS.exists(path) || LittleFS.remove(path);
}

}  // namespace

Esp32LittleFsArchiveStorage::Esp32LittleFsArchiveStorage()
    : mounted_(false) {}

bool Esp32LittleFsArchiveStorage::ensureMounted() {
    if (mounted_) return true;

    // Never auto-format on mount failure: formatting could destroy recoverable
    // user data after a transient filesystem or power problem.
    mounted_ = LittleFS.begin(false);
    if (!mounted_) return false;

    if (!LittleFS.exists("/smart-heart") &&
        !LittleFS.mkdir("/smart-heart")) {
        mounted_ = false;
        LittleFS.end();
        return false;
    }
    return true;
}

bool Esp32LittleFsArchiveStorage::readPath(
    const char* path,
    std::vector<std::uint8_t>& data) {
    if (!LittleFS.exists(path)) return false;

    File file = LittleFS.open(path, "r");
    if (!file || file.isDirectory()) {
        if (file) file.close();
        return false;
    }

    const std::size_t length = file.size();
    if (length == 0 || length > kMaximumArchiveBytes) {
        file.close();
        return false;
    }

    std::vector<std::uint8_t> candidate(length);
    const std::size_t bytesRead = file.read(candidate.data(), candidate.size());
    file.close();
    if (bytesRead != length) return false;

    data.swap(candidate);
    return true;
}

core::StorageStatus Esp32LittleFsArchiveStorage::read(
    std::vector<std::uint8_t>& data) {
    if (!ensureMounted()) return core::StorageStatus::IoError;

    std::vector<std::uint8_t> candidate;
    if (LittleFS.exists(kArchivePath)) {
        if (!readPath(kArchivePath, candidate)) return core::StorageStatus::IoError;
        data.swap(candidate);
        return core::StorageStatus::Ok;
    }

    // A power loss between moving the previous snapshot to backup and
    // promoting the fully-written temporary snapshot leaves this recoverable.
    if (LittleFS.exists(kBackupPath)) {
        if (!readPath(kBackupPath, candidate)) return core::StorageStatus::IoError;
        data.swap(candidate);
        return core::StorageStatus::Ok;
    }

    return core::StorageStatus::NotFound;
}

core::StorageStatus Esp32LittleFsArchiveStorage::write(
    const std::vector<std::uint8_t>& data) {
    if (!ensureMounted() || data.empty() || data.size() > kMaximumArchiveBytes) {
        return core::StorageStatus::IoError;
    }

    if (!removeIfPresent(kTemporaryPath)) return core::StorageStatus::IoError;

    File temporary = LittleFS.open(kTemporaryPath, "w");
    if (!temporary || temporary.isDirectory()) {
        if (temporary) temporary.close();
        return core::StorageStatus::IoError;
    }

    const std::size_t bytesWritten = temporary.write(data.data(), data.size());
    temporary.flush();
    temporary.close();
    if (bytesWritten != data.size()) {
        removeIfPresent(kTemporaryPath);
        return core::StorageStatus::IoError;
    }

    std::vector<std::uint8_t> verification;
    if (!readPath(kTemporaryPath, verification) || verification != data) {
        removeIfPresent(kTemporaryPath);
        return core::StorageStatus::IoError;
    }

    const bool hadPrimary = LittleFS.exists(kArchivePath);
    if (hadPrimary) {
        if (!removeIfPresent(kBackupPath) ||
            !LittleFS.rename(kArchivePath, kBackupPath)) {
            removeIfPresent(kTemporaryPath);
            return core::StorageStatus::IoError;
        }
    }

    if (!LittleFS.rename(kTemporaryPath, kArchivePath)) {
        if (hadPrimary && !LittleFS.rename(kBackupPath, kArchivePath)) {
            // Keep the backup intact for startup recovery if rollback fails.
        }
        removeIfPresent(kTemporaryPath);
        return core::StorageStatus::IoError;
    }

    verification.clear();
    if (!readPath(kArchivePath, verification) || verification != data) {
        removeIfPresent(kArchivePath);
        if (LittleFS.exists(kBackupPath)) {
            LittleFS.rename(kBackupPath, kArchivePath);
        }
        return core::StorageStatus::IoError;
    }

    // The new primary has been read back and verified. A leftover backup is
    // harmless and is removed best-effort; startup always prefers the primary.
    removeIfPresent(kBackupPath);
    return core::StorageStatus::Ok;
}

core::StorageStatus Esp32LittleFsArchiveStorage::clear() {
    if (!ensureMounted()) return core::StorageStatus::IoError;

    if (!removeIfPresent(kTemporaryPath) ||
        !removeIfPresent(kArchivePath) ||
        !removeIfPresent(kBackupPath)) {
        return core::StorageStatus::IoError;
    }
    return core::StorageStatus::Ok;
}

}  // namespace platform
}  // namespace smart_heart
