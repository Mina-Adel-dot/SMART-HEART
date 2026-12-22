#include "smart_heart/touch_calibration_record_codec.hpp"

namespace smart_heart {
namespace ui {
namespace {

constexpr std::uint8_t kMagic[4] = {'S', 'H', 'T', 'C'};
constexpr std::uint8_t kVersion = 1;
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

bool isValid(const TouchCalibration& value) {
    const std::uint8_t rotation = static_cast<std::uint8_t>(value.rotation);
    return value.minX >= 0 && value.maxX <= kMaximumRaw &&
        value.minY >= 0 && value.maxY <= kMaximumRaw &&
        value.maxX - value.minX >= kMinimumSpan &&
        value.maxY - value.minY >= kMinimumSpan &&
        rotation <= static_cast<std::uint8_t>(DisplayRotation::Deg270);
}

}  // namespace

bool encodeTouchCalibrationRecord(
    const TouchCalibration& calibration,
    std::uint8_t* output,
    std::size_t outputSize) {
    if (output == nullptr || outputSize != kTouchCalibrationRecordSize ||
        !isValid(calibration)) return false;

    for (std::size_t i = 0; i < sizeof(kMagic); ++i) output[i] = kMagic[i];
    output[4] = kVersion;
    writeU32(&output[5], calibration.minX);
    writeU32(&output[9], calibration.maxX);
    writeU32(&output[13], calibration.minY);
    writeU32(&output[17], calibration.maxY);
    output[21] = static_cast<std::uint8_t>(calibration.rotation);
    const std::uint32_t checksum = crc32(output, 22);
    output[22] = static_cast<std::uint8_t>(checksum);
    output[23] = static_cast<std::uint8_t>(checksum >> 8);
    output[24] = static_cast<std::uint8_t>(checksum >> 16);
    output[25] = static_cast<std::uint8_t>(checksum >> 24);
    return true;
}

bool decodeTouchCalibrationRecord(
    const std::uint8_t* input,
    std::size_t inputSize,
    TouchCalibration& output) {
    if (input == nullptr || inputSize != kTouchCalibrationRecordSize) return false;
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

    TouchCalibration candidate;
    candidate.minX = readU32(&input[5]);
    candidate.maxX = readU32(&input[9]);
    candidate.minY = readU32(&input[13]);
    candidate.maxY = readU32(&input[17]);
    candidate.rotation = static_cast<DisplayRotation>(input[21]);
    if (!isValid(candidate)) return false;

    output = candidate;
    return true;
}

}  // namespace ui
}  // namespace smart_heart
