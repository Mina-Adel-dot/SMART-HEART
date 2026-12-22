#pragma once

#include <FS.h>
#include <mbedtls/sha256.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace smart_heart {
namespace platform {

// Bounded streaming media writer for an already-mounted filesystem.
// The caller owns SD/SPI mounting; this class never formats or mounts a card.
class Esp32SdMediaStorage {
public:
    explicit Esp32SdMediaStorage(fs::FS& filesystem);
    ~Esp32SdMediaStorage();

    Esp32SdMediaStorage(const Esp32SdMediaStorage&) = delete;
    Esp32SdMediaStorage& operator=(const Esp32SdMediaStorage&) = delete;

    bool begin(const std::string& mediaId, std::size_t expectedBytes,
               const std::string& expectedSha256);
    bool writeChunk(const std::uint8_t* data, std::size_t size);
    bool finish(std::string& committedPath);
    bool verifyExisting(const std::string& mediaId, std::size_t expectedBytes,
                        const std::string& expectedSha256, std::string& verifiedPath);
    void abort();

    bool isWriting() const;
    std::size_t bytesWritten() const;

private:
    bool validMediaId(const std::string& value) const;
    bool validSha256(const std::string& value) const;
    bool hashFile(const std::string& path, std::uint8_t digest[32]);

    fs::FS& filesystem_;
    File file_;
    mbedtls_sha256_context sha_;
    std::string mediaId_;
    std::string temporaryPath_;
    std::string finalPath_;
    std::string expectedSha256_;
    std::size_t expectedBytes_;
    std::size_t bytesWritten_;
    bool active_;
};

}  // namespace platform
}  // namespace smart_heart
