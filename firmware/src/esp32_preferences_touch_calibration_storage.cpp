#include "smart_heart/esp32_preferences_touch_calibration_storage.hpp"

#include <Preferences.h>

#include <cstddef>
#include <cstdint>

namespace smart_heart {
namespace platform {
namespace {

constexpr char kNamespace[] = "shtouch";
constexpr char kKey[] = "calibration";
constexpr std::uint8_t kMagic[4] = {'S', 'H', 'T', 'C'};
constexpr std::uint8_t kVersion = 1;
constexpr std::size_t kRecordSize = 26;
constexpr std::int32_t kMinimumSpan = 100;
constexpr std::int32_t kMaximumRaw = 4095;

std::uint32_t crc32(const std::uint8_t* data, std::size_t size) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }
    return ~crc;
}

void writeU32(std::uint8_t* output, std::int32_t value) {
    const std::uint32_t raw = static_cast<std::uint32_t>(value);
    output[0] = static_cast<std::uint8_t>(raw);
    output[1] = static_cast<std::uint8_t>(raw >> 8);
    output[2] = static_cast<std::uint8_t>(raw >> 16);
    output[3] = static_cast<std::uint8_t>(raw >> 24);
}

std::int32_t readU32(const std::uint8_t* input) {
    const std::uint32_t raw =
        static_cast<std::uint32_t>(input[0]) |
        (static_cast<std::uint32_t>(input[1]) << 8) |
        (static_cast<std::uint32_t>(input[2]) << 16) |
        (static_cast<std::uint32_t>(input[3]) << 24);
    return static_cast<std::int32_t>(raw);
}

bool isValid(const ui::TouchCalibration& value) {
    const std::uint8_t rotation = static_cast<std::uint8_t>(value.rotation);
    return value.minX >= 0 && value.maxX <= kMaximumRaw &&
        value.minY >= 0 && value.maxY <= kMaximumRaw &&
        value.maxX - value.minX >= kMinimumSpan &&
        value.maxY - value.minY >= kMinimumSpan &&
        rotation <= static_cast<std::uint8_t>(ui::DisplayRotation::Deg270);
}

bool encode(const ui::TouchCalibration& value, std::uint8_t* output) {
    if (!isValid(value)) return false;
    for (std::size_t i = 0; i < sizeof(kMagic); ++i) output[i] = kMagic[i];
    output[4] = kVersion;
    writeU32(&output[5], value.minX);
    writeU32(&output[9], value.maxX);
    writeU32(&output[13], value.minY);
    writeU32(&output[17], value.maxY);
    output[21] = static_cast<std::uint8_t>(value.rotation);
    const std::uint32_t checksum = crc32(output, 22);
    output[22] = static_cast<std::uint8_t>(checksum);
    output[23] = static_cast<std::uint8_t>(checksum >> 8);
    output[24] = static_cast<std::uint8_t>(checksum >> 16);
    output[25] = static_cast<std::uint8_t>(checksum >> 24);
    return true;
}

bool decode(const std::uint8_t* input, ui::TouchCalibration& output) {
    for (std::size_t i = 0; i < sizeof(kMagic); ++i) {
        if (input[i] != kMagic[i]) return false;
    }
    if (input[4] != kVersion) return false;
    const std::uint32_t expected =
        static_cast<std::uint32_t>(input[22]) |
        (static_cast<std::uint32_t>(input[23]) << 8) |
        (static_cast<std::uint32_t>(input[24]) << 16) |
        (static_cast<std::uint32_t>(input[25]) << 24);
    if (crc32(input, 22) != expected) return false;

    ui::TouchCalibration candidate;
    candidate.minX = readU32(&input[5]);
    candidate.maxX = readU32(&input[9]);
    candidate.minY = readU32(&input[13]);
    candidate.maxY = readU32(&input[17]);
    candidate.rotation = static_cast<ui::DisplayRotation>(input[21]);
    if (!isValid(candidate)) return false;
    output = candidate;
    return true;
}

}  // namespace

bool Esp32PreferencesTouchCalibrationStorage::load(
    ui::TouchCalibration& output) {
    Preferences preferences;
    if (!preferences.begin(kNamespace, true)) return false;
    const std::size_t length = preferences.getBytesLength(kKey);
    if (length != kRecordSize) {
        preferences.end();
        return false;
    }

    std::uint8_t record[kRecordSize] = {};
    const std::size_t read = preferences.getBytes(kKey, record, sizeof(record));
    preferences.end();
    if (read != sizeof(record)) return false;

    ui::TouchCalibration candidate;
    if (!decode(record, candidate)) return false;
    output = candidate;
    return true;
}

bool Esp32PreferencesTouchCalibrationStorage::save(
    const ui::TouchCalibration& calibration) {
    std::uint8_t record[kRecordSize] = {};
    if (!encode(calibration, record)) return false;

    Preferences preferences;
    if (!preferences.begin(kNamespace, false)) return false;
    const std::size_t written = preferences.putBytes(kKey, record, sizeof(record));
    std::uint8_t verify[kRecordSize] = {};
    const std::size_t read = written == sizeof(record)
        ? preferences.getBytes(kKey, verify, sizeof(verify)) : 0;
    preferences.end();
    if (read != sizeof(record)) return false;
    for (std::size_t i = 0; i < sizeof(record); ++i) {
        if (record[i] != verify[i]) return false;
    }
    return true;
}

bool Esp32PreferencesTouchCalibrationStorage::clear() {
    Preferences preferences;
    if (!preferences.begin(kNamespace, false)) return false;
    const bool exists = preferences.isKey(kKey);
    const bool removed = !exists || preferences.remove(kKey);
    preferences.end();
    return removed;
}

}  // namespace platform
}  // namespace smart_heart
