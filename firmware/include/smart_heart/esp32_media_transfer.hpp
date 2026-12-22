#pragma once

#include "smart_heart/device_connection_config.hpp"
#include "smart_heart/esp32_cyd_display_surface.hpp"

#include <FS.h>

#include <cstddef>
#include <string>

namespace smart_heart {
namespace platform {

enum class MediaTransferStatus {
    Displayed,
    InvalidCommand,
    SecureTransportUnavailable,
    HttpRejected,
    ContentLengthMismatch,
    StorageFailure,
    IntegrityFailure,
    DecodeFailure
};

// Performs one bounded authenticated HTTPS transfer on an already-provisioned
// connection. It never starts Wi-Fi, follows redirects, or weakens TLS.
class Esp32MediaTransfer {
public:
    MediaTransferStatus downloadAndDisplay(
        const core::DeviceConnectionConfig& config,
        const std::string& deviceId,
        const std::string& mediaId,
        std::size_t expectedBytes,
        const std::string& expectedSha256,
        const std::string& downloadPath,
        fs::FS& filesystem,
        Esp32CydDisplaySurface& display);
};

}  // namespace platform
}  // namespace smart_heart
