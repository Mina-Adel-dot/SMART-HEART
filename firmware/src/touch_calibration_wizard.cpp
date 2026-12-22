#include "smart_heart/touch_calibration_wizard.hpp"

#include <cstdlib>
#include <limits>

namespace smart_heart {
namespace ui {
namespace {

constexpr std::int32_t kMinimumAxisSpan = 100;
constexpr std::int32_t kMaximumRawCoordinate = 4095;
constexpr std::int32_t kMaximumCornerError = 48;

const Point kTargets[4] = {
    {12, 12}, {307, 12}, {307, 227}, {12, 227}
};

std::int32_t absolute(std::int32_t value) {
    return value < 0 ? -value : value;
}

std::int64_t square(std::int32_t value) {
    return static_cast<std::int64_t>(value) * value;
}

}  // namespace

TouchCalibrationWizard::TouchCalibrationWizard()
    : status_(TouchCalibrationWizardStatus::Idle),
      completed_(0),
      calibration_{} {}

void TouchCalibrationWizard::start() {
    completed_ = 0;
    calibration_ = {};
    status_ = TouchCalibrationWizardStatus::AwaitTopLeft;
}

void TouchCalibrationWizard::reset() {
    completed_ = 0;
    calibration_ = {};
    status_ = TouchCalibrationWizardStatus::Idle;
}

TouchCalibrationWizardStatus TouchCalibrationWizard::status() const {
    return status_;
}

Point TouchCalibrationWizard::target() const {
    return completed_ < 4 ? kTargets[completed_] : Point{};
}

std::uint8_t TouchCalibrationWizard::completedPoints() const {
    return completed_;
}

bool TouchCalibrationWizard::calibration(TouchCalibration& output) const {
    if (status_ != TouchCalibrationWizardStatus::Complete) return false;
    output = calibration_;
    return true;
}

TouchCalibrationWizardStatus TouchCalibrationWizard::submit(
    const RawTouchPoint& sample) {
    if (status_ == TouchCalibrationWizardStatus::Idle ||
        status_ == TouchCalibrationWizardStatus::Complete ||
        status_ == TouchCalibrationWizardStatus::InvalidCalibration) {
        return status_;
    }
    if (sample.x < 0 || sample.x > kMaximumRawCoordinate ||
        sample.y < 0 || sample.y > kMaximumRawCoordinate) {
        status_ = TouchCalibrationWizardStatus::InvalidCalibration;
        return status_;
    }

    samples_[completed_] = sample;
    ++completed_;
    if (completed_ == 4) {
        status_ = finalize()
            ? TouchCalibrationWizardStatus::Complete
            : TouchCalibrationWizardStatus::InvalidCalibration;
        return status_;
    }

    static const TouchCalibrationWizardStatus next[] = {
        TouchCalibrationWizardStatus::AwaitTopRight,
        TouchCalibrationWizardStatus::AwaitBottomRight,
        TouchCalibrationWizardStatus::AwaitBottomLeft
    };
    status_ = next[completed_ - 1];
    return status_;
}

bool TouchCalibrationWizard::finalize() {
    std::int32_t minX = samples_[0].x;
    std::int32_t maxX = samples_[0].x;
    std::int32_t minY = samples_[0].y;
    std::int32_t maxY = samples_[0].y;
    for (std::uint8_t i = 1; i < 4; ++i) {
        if (samples_[i].x < minX) minX = samples_[i].x;
        if (samples_[i].x > maxX) maxX = samples_[i].x;
        if (samples_[i].y < minY) minY = samples_[i].y;
        if (samples_[i].y > maxY) maxY = samples_[i].y;
    }

    if (maxX - minX < kMinimumAxisSpan ||
        maxY - minY < kMinimumAxisSpan) return false;

    TouchCoordinateMapper mapper;
    const DisplayRotation rotations[] = {
        DisplayRotation::Deg0,
        DisplayRotation::Deg90,
        DisplayRotation::Deg180,
        DisplayRotation::Deg270
    };

    std::int64_t bestError = std::numeric_limits<std::int64_t>::max();
    bool found = false;
    TouchCalibration best{};
    for (DisplayRotation rotation : rotations) {
        TouchCalibration candidate{minX, maxX, minY, maxY, rotation};
        std::int64_t totalError = 0;
        bool valid = true;
        for (std::uint8_t i = 0; i < 4; ++i) {
            Point mapped{};
            if (!mapper.map(samples_[i], candidate, mapped)) {
                valid = false;
                break;
            }
            const std::int32_t dx = mapped.x - kTargets[i].x;
            const std::int32_t dy = mapped.y - kTargets[i].y;
            if (absolute(dx) > kMaximumCornerError ||
                absolute(dy) > kMaximumCornerError) {
                valid = false;
                break;
            }
            totalError += square(dx) + square(dy);
        }
        if (valid && totalError < bestError) {
            bestError = totalError;
            best = candidate;
            found = true;
        }
    }

    if (!found) return false;
    calibration_ = best;
    return true;
}

}  // namespace ui
}  // namespace smart_heart
