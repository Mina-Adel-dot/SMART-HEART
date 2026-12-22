#include "smart_heart/esp32_media_transfer.hpp"

#include "smart_heart/esp32_sd_media_storage.hpp"
#include "smart_heart/message.hpp"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include <algorithm>
#include <cstdint>
#include <string>

namespace smart_heart {
namespace platform {
namespace {
constexpr std::size_t kMaximumImageBytes = 10U * 1024U * 1024U;
constexpr std::size_t kTransferChunkBytes = 2048U;

bool validMediaId(const std::string& value) {
    if (value.size() != 36) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const char c = value[i];
        const bool dash = i == 8 || i == 13 || i == 18 || i == 23;
        if (dash ? c != '-' : !((c >= '0' && c <= '9') ||
            (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

bool validSha256(const std::string& value) {
    if (value.size() != 64) return false;
    for (char c : value) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
              (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}
}  // namespace

MediaTransferStatus Esp32MediaTransfer::downloadAndDisplay(
    const core::DeviceConnectionConfig& config,
    const std::string& deviceId,
    const std::string& mediaId,
    std::size_t expectedBytes,
    const std::string& expectedSha256,
    const std::string& downloadPath,
    fs::FS& filesystem,
    Esp32CydDisplaySurface& display) {
    if (!config.isValid() || config.deviceId != deviceId ||
        !core::isValidDeviceId(deviceId) || !validMediaId(mediaId) ||
        !validSha256(expectedSha256) || expectedBytes < 4 ||
        expectedBytes > kMaximumImageBytes ||
        downloadPath != "/api/devices/" + deviceId +
            "/media/" + mediaId + "/content") {
        return MediaTransferStatus::InvalidCommand;
    }

    Esp32SdMediaStorage storage(filesystem);
    std::string existingPath;
    // A replay after a lost ACK must not redownload or overwrite a verified file.
    if (storage.verifyExisting(mediaId, expectedBytes, expectedSha256, existingPath)) {
        return display.drawJpegFromFilesystem(filesystem, existingPath.c_str())
            ? MediaTransferStatus::Displayed
            : MediaTransferStatus::DecodeFailure;
    }

    if (WiFi.status() != WL_CONNECTED) {
        return MediaTransferStatus::SecureTransportUnavailable;
    }

    WiFiClientSecure tls;
    tls.setCACert(config.rootCaPem.c_str());

    HTTPClient http;
    http.setConnectTimeout(10000);
    http.setTimeout(15000);
    http.setReuse(false);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);

    const std::string url = "https://" + config.host + ":" +
        std::to_string(config.port) + downloadPath;
    if (!http.begin(tls, url.c_str())) {
        return MediaTransferStatus::SecureTransportUnavailable;
    }

    http.addHeader("Authorization", ("Bearer " + config.deviceToken).c_str());
    const char* responseHeaders[] = {"Content-Type"};
    http.collectHeaders(responseHeaders, 1);
    const int responseCode = http.GET();
    if (responseCode != HTTP_CODE_OK) {
        http.end();
        return MediaTransferStatus::HttpRejected;
    }

    const int contentLength = http.getSize();
    String contentType = http.header("Content-Type");
    contentType.trim();
    const bool jpegContentType = contentType.equalsIgnoreCase("image/jpeg") ||
        contentType.startsWith("image/jpeg;");
    if (contentLength < 0 || static_cast<std::size_t>(contentLength) != expectedBytes) {
        http.end();
        return MediaTransferStatus::ContentLengthMismatch;
    }
    if (!jpegContentType) {
        http.end();
        return MediaTransferStatus::HttpRejected;
    }

    if (!storage.begin(mediaId, expectedBytes, expectedSha256)) {
        http.end();
        return MediaTransferStatus::StorageFailure;
    }

    auto* stream = http.getStreamPtr();
    if (stream == nullptr) {
        http.end();
        storage.abort();
        return MediaTransferStatus::HttpRejected;
    }

    std::uint8_t buffer[kTransferChunkBytes];
    std::size_t remaining = expectedBytes;
    while (remaining > 0) {
        const std::size_t requested = std::min(remaining, sizeof(buffer));
        const std::size_t received = stream->readBytes(buffer, requested);
        if (received == 0 || !storage.writeChunk(buffer, received)) {
            http.end();
            storage.abort();
            return MediaTransferStatus::StorageFailure;
        }
        remaining -= received;
        delay(0);
    }

    http.end();
    std::string committedPath;
    if (!storage.finish(committedPath)) {
        storage.abort();
        return MediaTransferStatus::IntegrityFailure;
    }

    return display.drawJpegFromFilesystem(filesystem, committedPath.c_str())
        ? MediaTransferStatus::Displayed
        : MediaTransferStatus::DecodeFailure;
}

}  // namespace platform
}  // namespace smart_heart
