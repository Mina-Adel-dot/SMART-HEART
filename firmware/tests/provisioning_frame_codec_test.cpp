#include "smart_heart/provisioning_frame_codec.hpp"

#include <cassert>
#include <cstdint>
#include <vector>

using namespace smart_heart::core;

namespace {
DeviceConnectionConfig validConfig() {
    DeviceConnectionConfig config;
    config.wifiSsid = "SMART-HEART-TEST";
    config.wifiPassword = "test-password";
    config.host = "smart-heart.example.com";
    config.port = 443;
    config.deviceId = "device_123";
    config.deviceToken = std::string(64, 'a');
    config.rootCaPem =
        "-----BEGIN CERTIFICATE-----\n"
        "QUJDRA==\n"
        "-----END CERTIFICATE-----\n";
    return config;
}
}

int main() {
    DeviceConnectionConfig source = validConfig();
    std::vector<std::uint8_t> frame;
    assert(ProvisioningFrameCodec::encode(source, frame) ==
        ProvisioningFrameStatus::Ok);
    assert(frame.size() <= ProvisioningFrameCodec::kMaximumFrameBytes);

    DeviceConnectionConfig decoded;
    assert(ProvisioningFrameCodec::decode(
        frame.data(), frame.size(), decoded) == ProvisioningFrameStatus::Ok);
    assert(decoded.wifiSsid == source.wifiSsid);
    assert(decoded.wifiPassword == source.wifiPassword);
    assert(decoded.host == source.host);
    assert(decoded.port == source.port);
    assert(decoded.deviceId == source.deviceId);
    assert(decoded.deviceToken == source.deviceToken);
    assert(decoded.rootCaPem == source.rootCaPem);

    DeviceConnectionConfig unchanged = validConfig();
    unchanged.deviceId = "unchanged";
    std::vector<std::uint8_t> corrupt = frame;
    corrupt[10] ^= 0x01U;
    assert(ProvisioningFrameCodec::decode(
        corrupt.data(), corrupt.size(), unchanged) ==
        ProvisioningFrameStatus::ChecksumMismatch);
    assert(unchanged.deviceId == "unchanged");

    assert(ProvisioningFrameCodec::decode(
        frame.data(), 0, unchanged) == ProvisioningFrameStatus::InvalidArgument);
    assert(ProvisioningFrameCodec::decode(
        frame.data(), frame.size() - 1, unchanged) ==
        ProvisioningFrameStatus::InvalidLength);

    std::vector<std::uint8_t> oversized(
        ProvisioningFrameCodec::kMaximumFrameBytes + 1, 0);
    assert(ProvisioningFrameCodec::decode(
        oversized.data(), oversized.size(), unchanged) ==
        ProvisioningFrameStatus::TooLarge);

    std::vector<std::uint8_t> invalid = frame;
    invalid[4] = 2;
    assert(ProvisioningFrameCodec::decode(
        invalid.data(), invalid.size(), unchanged) ==
        ProvisioningFrameStatus::UnsupportedVersion);

    DeviceConnectionConfig invalidSource = source;
    invalidSource.wifiPassword = "short";
    std::vector<std::uint8_t> invalidFrame;
    assert(ProvisioningFrameCodec::encode(invalidSource, invalidFrame) ==
        ProvisioningFrameStatus::InvalidConfiguration);

    return 0;
}
