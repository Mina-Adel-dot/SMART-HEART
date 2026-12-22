#pragma once

#include "smart_heart/touch_coordinate_mapper.hpp"

#include <cstddef>
#include <cstdint>

namespace smart_heart {
namespace ui {

constexpr std::size_t kTouchCalibrationRecordSize = 26;

// Encode/decode a versioned, CRC-protected non-secret calibration record.
// Output is assigned only after the complete record has passed validation.
bool encodeTouchCalibrationRecord(
    const TouchCalibration& calibration,
    std::uint8_t* output,
    std::size_t outputSize);

bool decodeTouchCalibrationRecord(
    const std::uint8_t* input,
    std::size_t inputSize,
    TouchCalibration& output);

}  // namespace ui
}  // namespace smart_heart
