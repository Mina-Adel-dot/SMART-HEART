#pragma once

#include "smart_heart/device_ui.hpp"

#include <cstdint>

namespace smart_heart {
namespace ui {

// Debounces raw touch contact and emits one navigation action per press.
// Coordinates must already be mapped into the logical 320x240 landscape space.
// Reusable stable-edge debouncer for calibration taps and other controls.
// update() returns true whenever the debounced state changes; inspect
// isPressed() to distinguish a press edge from a release edge.
class TouchPressDebouncer {
public:
    explicit TouchPressDebouncer(std::uint32_t debounceMs = 40);
    bool update(bool rawPressed, std::uint32_t nowMs);
    bool isPressed() const;

private:
    std::uint32_t debounceMs_;
    std::uint32_t candidateSinceMs_;
    bool candidatePressed_;
    bool stablePressed_;
};

class TouchNavigationController {
public:
    explicit TouchNavigationController(std::uint32_t debounceMs = 30);

    // Returns true only when a debounced press changes the active screen.
    // Call regularly with both pressed and released samples.
    bool update(bool pressed, Point point, std::uint32_t nowMs,
                NavigationState& navigation);

    bool isPressed() const;
    std::uint32_t debounceMs() const;

private:
    std::uint32_t debounceMs_;
    std::uint32_t candidateSinceMs_;
    bool candidatePressed_;
    bool stablePressed_;
};

}  // namespace ui
}  // namespace smart_heart
