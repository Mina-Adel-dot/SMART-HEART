#include "smart_heart/touch_coordinate_mapper.hpp"

#include <cassert>
#include <cstdint>
#include <limits>

using namespace smart_heart;

namespace {

void expect(ui::TouchCoordinateMapper& mapper,
            const ui::TouchCalibration& calibration,
            std::int32_t rawX, std::int32_t rawY,
            std::int16_t expectedX, std::int16_t expectedY) {
    ui::Point point{};
    assert(mapper.map({rawX, rawY}, calibration, point));
    assert(point.x == expectedX);
    assert(point.y == expectedY);
}

}  // namespace

int main() {
    ui::TouchCoordinateMapper mapper;
    const ui::TouchCalibration base{100, 1100, 200, 1000,
                                    ui::DisplayRotation::Deg0};

    // Verify every raw corner for each supported display rotation.
    expect(mapper, base, 100, 200, 0, 0);
    expect(mapper, base, 1100, 200, 319, 0);
    expect(mapper, base, 100, 1000, 0, 239);
    expect(mapper, base, 1100, 1000, 319, 239);

    ui::TouchCalibration rotated = base;
    rotated.rotation = ui::DisplayRotation::Deg90;
    expect(mapper, rotated, 100, 200, 0, 239);
    expect(mapper, rotated, 1100, 200, 0, 0);
    expect(mapper, rotated, 100, 1000, 319, 239);
    expect(mapper, rotated, 1100, 1000, 319, 0);

    rotated.rotation = ui::DisplayRotation::Deg180;
    expect(mapper, rotated, 100, 200, 319, 239);
    expect(mapper, rotated, 1100, 200, 0, 239);
    expect(mapper, rotated, 100, 1000, 319, 0);
    expect(mapper, rotated, 1100, 1000, 0, 0);

    rotated.rotation = ui::DisplayRotation::Deg270;
    expect(mapper, rotated, 100, 200, 319, 0);
    expect(mapper, rotated, 1100, 200, 319, 239);
    expect(mapper, rotated, 100, 1000, 0, 0);
    expect(mapper, rotated, 1100, 1000, 0, 239);

    ui::Point point{};
    assert(!mapper.map({99, 200}, base, point));
    assert(!mapper.map({100, 1001}, base, point));

    const ui::TouchCalibration zeroRange{100, 100, 200, 1000,
                                         ui::DisplayRotation::Deg0};
    assert(!mapper.map({100, 500}, zeroRange, point));

    const ui::TouchCalibration reversedRange{1100, 100, 200, 1000,
                                             ui::DisplayRotation::Deg0};
    assert(!mapper.map({500, 500}, reversedRange, point));

    ui::TouchCalibration invalidRotation = base;
    invalidRotation.rotation = static_cast<ui::DisplayRotation>(255);
    assert(!mapper.map({500, 500}, invalidRotation, point));

    const ui::TouchCalibration wideRange{
        std::numeric_limits<std::int32_t>::min(),
        std::numeric_limits<std::int32_t>::max(),
        std::numeric_limits<std::int32_t>::min(),
        std::numeric_limits<std::int32_t>::max(),
        ui::DisplayRotation::Deg0
    };
    assert(mapper.map({0, 0}, wideRange, point));
    assert(point.x >= 159 && point.x <= 160);
    assert(point.y >= 119 && point.y <= 120);

    return 0;
}
