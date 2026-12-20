#include "smart_heart/touch_coordinate_mapper.hpp"

#include <cassert>

using namespace smart_heart;

int main() {
    ui::TouchCoordinateMapper mapper;
    const ui::TouchCalibration base{100, 1100, 200, 1000,
                                    ui::DisplayRotation::Deg0};
    ui::Point point{};

    assert(mapper.map({100, 200}, base, point));
    assert(point.x == 0 && point.y == 0);
    assert(mapper.map({1100, 1000}, base, point));
    assert(point.x == 319 && point.y == 239);

    ui::TouchCalibration rotated = base;
    rotated.rotation = ui::DisplayRotation::Deg90;
    assert(mapper.map({100, 200}, rotated, point));
    assert(point.x == 0 && point.y == 239);
    assert(mapper.map({1100, 1000}, rotated, point));
    assert(point.x == 319 && point.y == 0);

    rotated.rotation = ui::DisplayRotation::Deg180;
    assert(mapper.map({100, 200}, rotated, point));
    assert(point.x == 319 && point.y == 239);

    rotated.rotation = ui::DisplayRotation::Deg270;
    assert(mapper.map({100, 200}, rotated, point));
    assert(point.x == 319 && point.y == 0);

    assert(!mapper.map({99, 200}, base, point));
    assert(!mapper.map({100, 1001}, base, point));

    const ui::TouchCalibration invalid{100, 100, 200, 1000,
                                       ui::DisplayRotation::Deg0};
    assert(!mapper.map({100, 500}, invalid, point));

    return 0;
}
