#include "smart_heart/esp32_preferences_configuration_storage.hpp"

#include <cstring>

namespace smart_heart {
namespace platform {
namespace {

const char* kNamespace = "smheartcfg";
const char* kKey = "config";
const std::uint8_t kMagic[4] = {'S', 'H', 'C', 'F'};
const std::uint8_t kFormatVersion = 1;
const std::size_t kRecordSize = 32;
const std::size_t kChecksumOffset = 28;

void writeU16(std::uint8_t* bytes, std::size_t& offset, std::uint16_t value) {
    bytes[offset++] = static_cast<std::uint8_t>(value);
    bytes[offset++] = static_cast<std::uint8_t>(value >> 8);
}

void writeU32(std::uint8_t* bytes, std::size_t& offset, std::uint32_t value) {
    bytes[offset++] = static_cast<std::uint8_t>(value);
    bytes[offset++] = static_cast<std::uint8_t>(value >> 8);
    bytes[offset++] = static_cast<std::uint8_t>(value >> 16);
    bytes[offset++] = static_cast<std::uint8_t>(value >> 24);
}

std::uint16_t readU16(const std::uint8_t* bytes, std::size_t& offset) {
    const std::uint16_t value = static_cast<std::uint16_t>(bytes[offset]) |
        static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[offset + 1]) << 8);
    offset += 2;
    return value;
}

std::uint32_t readU32(const std::uint8_t* bytes, std::size_t& offset) {
    const std::uint32_t value =
        static_cast<std::uint32_t>(bytes[offset]) |
        (static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
        (static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
        (static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
    offset += 4;
    return value;
}

std::uint32_t crc32(const std::uint8_t* bytes, std::size_t size) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }
    return ~crc;
}

bool encodeRecord(
    const core::DeviceConfigurationRecord& record,
    std::uint8_t* bytes) {
    if (!core::isValidDeviceConfiguration(record.configuration)) return false;
    std::memcpy(bytes, kMagic, sizeof(kMagic));
    bytes[4] = kFormatVersion;
    std::size_t offset = 5;
    writeU32(bytes, offset, record.version);
    const core::DeviceConfiguration& config = record.configuration;
    bytes[offset++] = static_cast<std::uint8_t>(config.colorMode);
    bytes[offset++] = static_cast<std::uint8_t>(config.preset);
    bytes[offset++] = config.red;
    bytes[offset++] = config.green;
    bytes[offset++] = config.blue;
    bytes[offset++] = config.brightness;
    bytes[offset++] = static_cast<std::uint8_t>(config.effect);
    writeU32(bytes, offset, config.periodMs);
    bytes[offset++] = config.ambientEnabled ? 1U : 0U;
    bytes[offset++] = config.quietHoursEnabled ? 1U : 0U;
    writeU16(bytes, offset, config.quietHoursStartMinute);
    writeU16(bytes, offset, config.quietHoursEndMinute);
    bytes[offset++] = config.privacyPinEnabled ? 1U : 0U;
    bytes[offset++] = config.hideSecretMessagePreviews ? 1U : 0U;
    if (offset != kChecksumOffset) return false;
    writeU32(bytes, offset, crc32(bytes, kChecksumOffset));
    return offset == kRecordSize;
}

bool decodeRecord(
    const std::uint8_t* bytes,
    core::DeviceConfigurationRecord& record) {
    std::size_t checksumOffset = kChecksumOffset;
    const std::uint32_t expectedChecksum = readU32(bytes, checksumOffset);
    if (std::memcmp(bytes, kMagic, sizeof(kMagic)) != 0 ||
        bytes[4] != kFormatVersion ||
        expectedChecksum != crc32(bytes, kChecksumOffset)) {
        return false;
    }

    std::size_t offset = 5;
    record.version = readU32(bytes, offset);
    core::DeviceConfiguration config;
    config.colorMode = static_cast<core::DeviceColorMode>(bytes[offset++]);
    config.preset = static_cast<core::DeviceColorPreset>(bytes[offset++]);
    config.red = bytes[offset++];
    config.green = bytes[offset++];
    config.blue = bytes[offset++];
    config.brightness = bytes[offset++];
    config.effect = static_cast<core::DeviceLightingEffect>(bytes[offset++]);
    config.periodMs = readU32(bytes, offset);
    if (bytes[offset] > 1U) return false;
    config.ambientEnabled = bytes[offset++] != 0;
    if (bytes[offset] > 1U) return false;
    config.quietHoursEnabled = bytes[offset++] != 0;
    config.quietHoursStartMinute = readU16(bytes, offset);
    config.quietHoursEndMinute = readU16(bytes, offset);
    if (bytes[offset] > 1U) return false;
    config.privacyPinEnabled = bytes[offset++] != 0;
    if (bytes[offset] > 1U) return false;
    config.hideSecretMessagePreviews = bytes[offset++] != 0;
    if (offset != kChecksumOffset || !core::isValidDeviceConfiguration(config)) {
        return false;
    }
    record.configuration = config;
    return true;
}

}  // namespace

Esp32PreferencesConfigurationStorage::Esp32PreferencesConfigurationStorage() {}

core::DeviceConfigurationStorageStatus
Esp32PreferencesConfigurationStorage::load(core::DeviceConfigurationRecord& record) {
    if (!preferences_.begin(kNamespace, true)) {
        return core::DeviceConfigurationStorageStatus::IoError;
    }
    const std::size_t length = preferences_.getBytesLength(kKey);
    if (length == 0) {
        preferences_.end();
        return core::DeviceConfigurationStorageStatus::NotFound;
    }
    if (length != kRecordSize) {
        preferences_.end();
        return core::DeviceConfigurationStorageStatus::CorruptData;
    }

    std::uint8_t bytes[kRecordSize] = {};
    const std::size_t read = preferences_.getBytes(kKey, bytes, sizeof(bytes));
    preferences_.end();
    if (read != sizeof(bytes)) {
        return core::DeviceConfigurationStorageStatus::IoError;
    }
    if (!decodeRecord(bytes, record)) {
        return core::DeviceConfigurationStorageStatus::CorruptData;
    }
    return core::DeviceConfigurationStorageStatus::Ok;
}

core::DeviceConfigurationStorageStatus
Esp32PreferencesConfigurationStorage::save(const core::DeviceConfigurationRecord& record) {
    std::uint8_t bytes[kRecordSize] = {};
    if (!encodeRecord(record, bytes)) {
        return core::DeviceConfigurationStorageStatus::IoError;
    }
    if (!preferences_.begin(kNamespace, false)) {
        return core::DeviceConfigurationStorageStatus::IoError;
    }
    const std::size_t written = preferences_.putBytes(kKey, bytes, sizeof(bytes));
    preferences_.end();
    if (written != sizeof(bytes)) {
        return core::DeviceConfigurationStorageStatus::IoError;
    }

    // Re-open read-only and verify the committed record before reporting success.
    // This is a read-back integrity check, not a substitute for encrypted NVS.
    if (!preferences_.begin(kNamespace, true)) {
        return core::DeviceConfigurationStorageStatus::IoError;
    }
    std::uint8_t verified[kRecordSize] = {};
    const std::size_t verifiedLength = preferences_.getBytesLength(kKey);
    const std::size_t verifiedRead = verifiedLength == sizeof(verified)
        ? preferences_.getBytes(kKey, verified, sizeof(verified))
        : 0;
    preferences_.end();
    if (verifiedLength != sizeof(verified) ||
        verifiedRead != sizeof(verified) ||
        std::memcmp(bytes, verified, sizeof(bytes)) != 0) {
        return core::DeviceConfigurationStorageStatus::IoError;
    }
    return core::DeviceConfigurationStorageStatus::Ok;
}

}  // namespace platform
}  // namespace smart_heart
