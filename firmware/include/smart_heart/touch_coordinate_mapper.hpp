#pragma once

#include "smart_heart/device_ui.hpp"

#include <cstdint>

namespace smart_heart {
namespace ui {

enum class DisplayRotation : std::uint8_t {
    Deg0,
    Deg90,
    Deg180,
    Deg270
};

struct RawTouchPoint {
    std::int32_t x = 0;
    std::int32_t y = 0;
};

struct TouchCalibration {
    std::int32_t minX = 0;
    std::int32_t maxX = 0;
    std::int32_t minY = 0;
    std::int32_t maxY = 0;
    DisplayRotation rotation = DisplayRotation::Deg0;
};

// Converts calibrated controller coordinates into the fixed 320x240
// landscape UI coordinate space. Calibration values must come from the
// actual panel; no board-specific defaults are assumed.
class TouchCoordinateMapper {
public:
    bool map(const RawTouchPoint& raw,
             const TouchCalibration& calibration,
             Point& logical) const;
};

}  // namespace ui
}  // namespace smart_heart
