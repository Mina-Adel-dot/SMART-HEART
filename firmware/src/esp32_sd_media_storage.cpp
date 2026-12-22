#include "smart_heart/esp32_sd_media_storage.hpp"

#include <Arduino.h>

#include <cstdio>
#include <cstring>

namespace smart_heart {
namespace platform {
namespace {
constexpr std::size_t kMaximumMediaBytes = 10U * 1024U * 1024U;
constexpr std::size_t kMaximumChunkBytes = 4096U;
constexpr char kMediaDirectory[] = "/smart-heart/media";

std::string hexDigest(const std::uint8_t digest[32]) {
    char output[65] = {};
    for (std::size_t i = 0; i < 32; ++i) {
        std::snprintf(output + (i * 2), 3, "%02x", digest[i]);
    }
    return std::string(output);
}
}  // namespace

Esp32SdMediaStorage::Esp32SdMediaStorage(fs::FS& filesystem)
    : filesystem_(filesystem), expectedBytes_(0), bytesWritten_(0), active_(false) {
    mbedtls_sha256_init(&sha_);
}

Esp32SdMediaStorage::~Esp32SdMediaStorage() {
    abort();
    mbedtls_sha256_free(&sha_);
}

bool Esp32SdMediaStorage::validMediaId(const std::string& value) const {
    if (value.size() != 36) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const char c = value[i];
        const bool dash = i == 8 || i == 13 || i == 18 || i == 23;
        if (dash ? c != '-' : !((c >= '0' && c <= '9') ||
            (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

bool Esp32SdMediaStorage::validSha256(const std::string& value) const {
    if (value.size() != 64) return false;
    for (char c : value) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
              (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

bool Esp32SdMediaStorage::begin(
    const std::string& mediaId, std::size_t expectedBytes,
    const std::string& expectedSha256) {
    if (active_ || !validMediaId(mediaId) || !validSha256(expectedSha256) ||
        expectedBytes < 4 || expectedBytes > kMaximumMediaBytes) return false;
    if (!filesystem_.exists("/smart-heart") &&
        !filesystem_.mkdir("/smart-heart")) return false;
    if (!filesystem_.exists(kMediaDirectory) &&
        !filesystem_.mkdir(kMediaDirectory)) return false;

    mediaId_ = mediaId;
    expectedBytes_ = expectedBytes;
    bytesWritten_ = 0;
    expectedSha256_ = expectedSha256;
    temporaryPath_ = std::string(kMediaDirectory) + "/" + mediaId_ + ".part";
    finalPath_ = std::string(kMediaDirectory) + "/" + mediaId_ + ".jpg";

    // Never overwrite a completed image. A partial file from an interrupted
    // prior transfer is disposable because its UUID-scoped final file is absent.
    if (filesystem_.exists(finalPath_)) return false;
    if (filesystem_.exists(temporaryPath_) &&
        !filesystem_.remove(temporaryPath_.c_str())) return false;
    file_ = filesystem_.open(temporaryPath_.c_str(), FILE_WRITE);
    if (!file_) return false;
    if (mbedtls_sha256_starts_ret(&sha_, 0) != 0) {
        file_.close();
        filesystem_.remove(temporaryPath_.c_str());
        return false;
    }
    active_ = true;
    return true;
}

bool Esp32SdMediaStorage::writeChunk(const std::uint8_t* data, std::size_t size) {
    if (!active_ || data == nullptr || size == 0 || size > kMaximumChunkBytes ||
        size > expectedBytes_ - bytesWritten_) return false;
    if (file_.write(data, size) != size) {
        abort();
        return false;
    }
    if (mbedtls_sha256_update_ret(&sha_, data, size) != 0) {
        abort();
        return false;
    }
    bytesWritten_ += size;
    return true;
}

bool Esp32SdMediaStorage::hashFile(const std::string& path, std::uint8_t digest[32]) {
    File input = filesystem_.open(path.c_str(), FILE_READ);
    if (!input) return false;
    mbedtls_sha256_context context;
    mbedtls_sha256_init(&context);
    bool ok = mbedtls_sha256_starts_ret(&context, 0) == 0;
    std::uint8_t buffer[kMaximumChunkBytes];
    while (ok && input.available()) {
        const int count = input.read(buffer, sizeof(buffer));
        if (count <= 0 || mbedtls_sha256_update_ret(
            &context, buffer, static_cast<std::size_t>(count)) != 0) ok = false;
    }
    if (ok) ok = mbedtls_sha256_finish_ret(&context, digest) == 0;
    input.close();
    mbedtls_sha256_free(&context);
    return ok;
}

bool Esp32SdMediaStorage::finish(std::string& committedPath) {
    if (!active_) return false;
    file_.flush();
    file_.close();
    std::uint8_t digest[32] = {};
    const bool complete = bytesWritten_ == expectedBytes_ &&
        mbedtls_sha256_finish_ret(&sha_, digest) == 0 &&
        hexDigest(digest) == expectedSha256_;
    if (!complete) {
        filesystem_.remove(temporaryPath_.c_str());
        active_ = false;
        return false;
    }

    std::uint8_t readbackDigest[32] = {};
    if (!hashFile(temporaryPath_, readbackDigest) ||
        hexDigest(readbackDigest) != expectedSha256_ ||
        filesystem_.exists(finalPath_) ||
        !filesystem_.rename(temporaryPath_.c_str(), finalPath_.c_str())) {
        filesystem_.remove(temporaryPath_.c_str());
        active_ = false;
        return false;
    }

    committedPath = finalPath_;
    active_ = false;
    return true;
}

bool Esp32SdMediaStorage::verifyExisting(
    const std::string& mediaId, std::size_t expectedBytes,
    const std::string& expectedSha256, std::string& verifiedPath) {
    if (active_ || !validMediaId(mediaId) || !validSha256(expectedSha256) ||
        expectedBytes < 4 || expectedBytes > kMaximumMediaBytes) return false;
    const std::string path = std::string(kMediaDirectory) + "/" + mediaId + ".jpg";
    File existing = filesystem_.open(path.c_str(), FILE_READ);
    if (!existing) return false;
    const bool exactSize = existing.size() == expectedBytes;
    existing.close();
    if (!exactSize) return false;
    std::uint8_t digest[32] = {};
    if (!hashFile(path, digest) || hexDigest(digest) != expectedSha256) return false;
    verifiedPath = path;
    return true;
}

void Esp32SdMediaStorage::abort() {
    if (file_) file_.close();
    if (active_ && !temporaryPath_.empty()) filesystem_.remove(temporaryPath_.c_str());
    active_ = false;
}

bool Esp32SdMediaStorage::isWriting() const { return active_; }
std::size_t Esp32SdMediaStorage::bytesWritten() const { return bytesWritten_; }

}  // namespace platform
}  // namespace smart_heart
