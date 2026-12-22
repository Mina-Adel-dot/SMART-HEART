#include "smart_heart/touch_calibration_wizard.hpp"

#include <cassert>
#include <cstdint>

using namespace smart_heart::ui;

namespace {

std::int32_t interpolate(std::int32_t minimum, std::int32_t maximum,
                         std::int32_t numerator, std::int32_t denominator) {
    return minimum + static_cast<std::int32_t>(
        (static_cast<std::int64_t>(maximum - minimum) * numerator) / denominator);
}

RawTouchPoint rawFor(Point target, DisplayRotation rotation) {
    constexpr std::int32_t minX = 200;
    constexpr std::int32_t maxX = 3800;
    constexpr std::int32_t minY = 250;
    constexpr std::int32_t maxY = 3900;
    const std::int32_t nx = target.x;
    const std::int32_t ny = target.y;
    switch (rotation) {
        case DisplayRotation::Deg0:
            return {interpolate(minX, maxX, nx, 319),
                    interpolate(minY, maxY, ny, 239)};
        case DisplayRotation::Deg90:
            return {interpolate(minX, maxX, 239 - ny, 239),
                    interpolate(minY, maxY, nx, 319)};
        case DisplayRotation::Deg180:
            return {interpolate(minX, maxX, 319 - nx, 319),
                    interpolate(minY, maxY, 239 - ny, 239)};
        case DisplayRotation::Deg270:
            return {interpolate(minX, maxX, ny, 239),
                    interpolate(minY, maxY, 319 - nx, 319)};
    }
    return {};
}

void verifyRotation(DisplayRotation rotation) {
    TouchCalibrationWizard wizard;
    wizard.start();
    assert(wizard.status() == TouchCalibrationWizardStatus::AwaitTopLeft);
    assert(wizard.target().x == 12 && wizard.target().y == 12);

    const TouchCalibrationWizardStatus expected[] = {
        TouchCalibrationWizardStatus::AwaitTopRight,
        TouchCalibrationWizardStatus::AwaitBottomRight,
        TouchCalibrationWizardStatus::AwaitBottomLeft,
        TouchCalibrationWizardStatus::Complete
    };
    for (std::uint8_t i = 0; i < 4; ++i) {
        const RawTouchPoint sample = rawFor(wizard.target(), rotation);
        assert(wizard.submit(sample) == expected[i]);
        if (i < 3) assert(wizard.completedPoints() == i + 1);
    }

    TouchCalibration calibration{};
    assert(wizard.calibration(calibration));
    assert(calibration.rotation == rotation);
    assert(calibration.maxX - calibration.minX >= 100);
    assert(calibration.maxY - calibration.minY >= 100);

    TouchCoordinateMapper mapper;
    Point mapped{};
    assert(mapper.map(rawFor({12, 12}, rotation), calibration, mapped));
    assert(mapped.x <= 48 && mapped.y <= 48);
    assert(mapper.map(rawFor({307, 227}, rotation), calibration, mapped));
    assert(mapped.x >= 271 && mapped.y >= 191);
}

}  // namespace

int main() {
    TouchCalibrationWizard idle;
    assert(idle.status() == TouchCalibrationWizardStatus::Idle);
    assert(idle.submit({100, 100}) == TouchCalibrationWizardStatus::Idle);
    TouchCalibration unavailable{};
    assert(!idle.calibration(unavailable));

    verifyRotation(DisplayRotation::Deg0);
    verifyRotation(DisplayRotation::Deg90);
    verifyRotation(DisplayRotation::Deg180);
    verifyRotation(DisplayRotation::Deg270);

    TouchCalibrationWizard invalid;
    invalid.start();
    assert(invalid.submit({-1, 100}) ==
           TouchCalibrationWizardStatus::InvalidCalibration);
    assert(!invalid.calibration(unavailable));

    TouchCalibrationWizard insufficient;
    insufficient.start();
    insufficient.submit({100, 100});
    insufficient.submit({110, 110});
    insufficient.submit({120, 120});
    assert(insufficient.submit({130, 130}) ==
           TouchCalibrationWizardStatus::InvalidCalibration);
    assert(!insufficient.calibration(unavailable));

    insufficient.reset();
    assert(insufficient.status() == TouchCalibrationWizardStatus::Idle);
    assert(insufficient.completedPoints() == 0);
    return 0;
}
