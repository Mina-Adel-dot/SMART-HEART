#pragma once

#include "smart_heart/touch_coordinate_mapper.hpp"

#include <cstdint>

namespace smart_heart {
namespace ui {

enum class TouchCalibrationWizardStatus : std::uint8_t {
    Idle,
    AwaitTopLeft,
    AwaitTopRight,
    AwaitBottomRight,
    AwaitBottomLeft,
    Complete,
    InvalidCalibration
};

// Four-point calibration with candidate transforms evaluated against the
// existing mapper. Call submit() once per deliberate corner tap; callers must
// debounce and reject low-pressure samples before submitting.
class TouchCalibrationWizard {
public:
    TouchCalibrationWizard();

    void start();
    void reset();

    TouchCalibrationWizardStatus status() const;
    Point target() const;
    std::uint8_t completedPoints() const;
    bool calibration(TouchCalibration& output) const;

    TouchCalibrationWizardStatus submit(const RawTouchPoint& sample);

private:
    bool finalize();

    TouchCalibrationWizardStatus status_;
    RawTouchPoint samples_[4];
    std::uint8_t completed_;
    TouchCalibration calibration_;
};

}  // namespace ui
}  // namespace smart_heart
