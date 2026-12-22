#include "smart_heart/touch_navigation_controller.hpp"

namespace smart_heart {
namespace ui {

TouchPressDebouncer::TouchPressDebouncer(std::uint32_t debounceMs)
    : debounceMs_(debounceMs),
      candidateSinceMs_(0),
      candidatePressed_(false),
      stablePressed_(false) {}

bool TouchPressDebouncer::update(bool rawPressed, std::uint32_t nowMs) {
    if (rawPressed != candidatePressed_) {
        candidatePressed_ = rawPressed;
        candidateSinceMs_ = nowMs;
        return false;
    }
    if (candidatePressed_ == stablePressed_ ||
        static_cast<std::uint32_t>(nowMs - candidateSinceMs_) < debounceMs_) {
        return false;
    }
    stablePressed_ = candidatePressed_;
    return true;
}

bool TouchPressDebouncer::isPressed() const {
    return stablePressed_;
}

TouchNavigationController::TouchNavigationController(std::uint32_t debounceMs)
    : debounceMs_(debounceMs),
      candidateSinceMs_(0),
      candidatePressed_(false),
      stablePressed_(false) {}

bool TouchNavigationController::update(bool pressed, Point point,
                                       std::uint32_t nowMs,
                                       NavigationState& navigation) {
    if (pressed != candidatePressed_) {
        candidatePressed_ = pressed;
        candidateSinceMs_ = nowMs;
    }

    if (candidatePressed_ == stablePressed_ ||
        static_cast<std::uint32_t>(nowMs - candidateSinceMs_) < debounceMs_) {
        return false;
    }

    stablePressed_ = candidatePressed_;
    if (!stablePressed_) {
        return false;
    }

    // Trigger only on the debounced press edge. A held finger cannot repeat
    // navigation, and release samples never generate an action.
    return navigation.handleTouch(point);
}

bool TouchNavigationController::isPressed() const {
    return stablePressed_;
}

std::uint32_t TouchNavigationController::debounceMs() const {
    return debounceMs_;
}

}  // namespace ui
}  // namespace smart_heart
