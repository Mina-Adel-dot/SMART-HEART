#include "smart_heart/touch_coordinate_mapper.hpp"

namespace smart_heart {
namespace ui {
namespace {

bool normalize(std::int32_t value, std::int32_t minimum,
               std::int32_t maximum, std::int32_t& normalized) {
    if (maximum <= minimum || value < minimum || value > maximum) {
        return false;
    }

    const std::int64_t numerator =
        (static_cast<std::int64_t>(value) - minimum) * 10000;
    const std::int64_t denominator =
        static_cast<std::int64_t>(maximum) - minimum;
    normalized = static_cast<std::int32_t>(numerator / denominator);
    return true;
}

std::int16_t scaleTo(std::int32_t normalized, std::int16_t extent) {
    return static_cast<std::int16_t>(
        (static_cast<std::int64_t>(normalized) * (extent - 1)) / 10000);
}

}  // namespace

bool TouchCoordinateMapper::map(const RawTouchPoint& raw,
                                const TouchCalibration& calibration,
                                Point& logical) const {
    std::int32_t nx = 0;
    std::int32_t ny = 0;
    if (!normalize(raw.x, calibration.minX, calibration.maxX, nx) ||
        !normalize(raw.y, calibration.minY, calibration.maxY, ny)) {
        return false;
    }

    std::int32_t rotatedX = nx;
    std::int32_t rotatedY = ny;
    switch (calibration.rotation) {
        case DisplayRotation::Deg0:
            break;
        case DisplayRotation::Deg90:
            rotatedX = ny;
            rotatedY = 10000 - nx;
            break;
        case DisplayRotation::Deg180:
            rotatedX = 10000 - nx;
            rotatedY = 10000 - ny;
            break;
        case DisplayRotation::Deg270:
            rotatedX = 10000 - ny;
            rotatedY = nx;
            break;
        default:
            return false;
    }

    logical.x = scaleTo(rotatedX, kViewportWidth);
    logical.y = scaleTo(rotatedY, kViewportHeight);
    return true;
}

}  // namespace ui
}  // namespace smart_heart
