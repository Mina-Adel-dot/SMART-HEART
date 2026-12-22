#include "smart_heart/provisioning_frame_codec.hpp"

#include <cassert>
#include <cstdint>
#include <vector>

using namespace smart_heart::core;

namespace {
std::uint32_t testCrc32(const std::uint8_t* data, std::size_t size) {
    std::uint32_t crc = 0xFFFFFFFFUL;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned int bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320UL & mask);
        }
    }
    return ~crc;
}

void refreshChecksum(std::vector<std::uint8_t>& frame) {
    const std::size_t size = frame.size();
    const std::uint32_t crc = testCrc32(frame.data(), size - 4);
    frame[size - 4] = static_cast<std::uint8_t>((crc >> 24) & 0xFFU);
    frame[size - 3] = static_cast<std::uint8_t>((crc >> 16) & 0xFFU);
    frame[size - 2] = static_cast<std::uint8_t>((crc >> 8) & 0xFFU);
    frame[size - 1] = static_cast<std::uint8_t>(crc & 0xFFU);
}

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

    invalid = frame;
    invalid[0] = 'X';
    assert(ProvisioningFrameCodec::decode(
        invalid.data(), invalid.size(), unchanged) ==
        ProvisioningFrameStatus::InvalidMagic);

    invalid = frame;
    invalid[7] = static_cast<std::uint8_t>(invalid[7] + 1U);
    refreshChecksum(invalid);
    assert(ProvisioningFrameCodec::decode(
        invalid.data(), invalid.size(), unchanged) ==
        ProvisioningFrameStatus::InvalidLength);

    // The second TLV is the SSID field. Reusing tag 1 duplicates schema.
    invalid = frame;
    invalid[13] = 1;
    refreshChecksum(invalid);
    assert(ProvisioningFrameCodec::decode(
        invalid.data(), invalid.size(), unchanged) ==
        ProvisioningFrameStatus::InvalidPayload);

    invalid = frame;
    invalid[13] = 9;
    refreshChecksum(invalid);
    assert(ProvisioningFrameCodec::decode(
        invalid.data(), invalid.size(), unchanged) ==
        ProvisioningFrameStatus::InvalidPayload);

    DeviceConnectionConfig invalidSource = source;
    invalidSource.wifiPassword = "short";
    std::vector<std::uint8_t> invalidFrame;
    assert(ProvisioningFrameCodec::encode(invalidSource, invalidFrame) ==
        ProvisioningFrameStatus::InvalidConfiguration);

    return 0;
}
