#pragma once

#include "smart_heart/device_connection_config.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace smart_heart {
namespace core {

// USB provisioning envelope only. CRC32 detects transmission corruption; it
// does not authenticate the sender or encrypt the credential payload.
enum class ProvisioningFrameStatus {
    Ok,
    InvalidArgument,
    TooLarge,
    InvalidMagic,
    UnsupportedVersion,
    InvalidLength,
    ChecksumMismatch,
    InvalidPayload,
    InvalidConfiguration
};

class ProvisioningFrameCodec {
public:
    static const std::size_t kMaximumFrameBytes = 8192;
    static const std::size_t kMaximumPayloadBytes = 8180;

    static ProvisioningFrameStatus encode(
        const DeviceConnectionConfig& config,
        std::vector<std::uint8_t>& frame);

    static ProvisioningFrameStatus decode(
        const std::uint8_t* frame,
        std::size_t frameSize,
        DeviceConnectionConfig& config);
};

}  // namespace core
}  // namespace smart_heart
