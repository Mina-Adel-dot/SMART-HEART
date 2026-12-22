#pragma once

#include "smart_heart/touch_coordinate_mapper.hpp"

namespace smart_heart {
namespace platform {

// Stores only non-secret touchscreen calibration in a versioned, CRC-protected
// NVS record. Invalid records are rejected and never silently replaced.
class Esp32PreferencesTouchCalibrationStorage {
public:
    bool load(ui::TouchCalibration& output);
    bool save(const ui::TouchCalibration& calibration);
    bool clear();
};

}  // namespace platform
}  // namespace smart_heart
