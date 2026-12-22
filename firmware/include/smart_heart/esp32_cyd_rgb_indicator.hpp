#pragma once

#include "smart_heart/lighting.hpp"

namespace smart_heart {
namespace platform {

// Drives only the board's onboard active-low RGB indicator (GPIO 4/16/17).
// This is not the external 12-LED heart array driver.
class Esp32CydRgbIndicator {
public:
    void begin();
    void write(core::RgbColor color);
    void turnOff();
};

}  // namespace platform
}  // namespace smart_heart
