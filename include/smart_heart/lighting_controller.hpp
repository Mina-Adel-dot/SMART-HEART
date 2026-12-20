#pragma once

#include "smart_heart/lighting.hpp"

#include <cstdint>

namespace smart_heart {
namespace core {

// Coordinates lighting effects over time without depending on hardware APIs.
class LightingController {
public:
    explicit LightingController(const LightingConfig& config = LightingConfig());

    // Replace the active configuration and restart its effect phase at nowMs.
    void setConfig(const LightingConfig& config, std::uint32_t nowMs);

    // Advance the active effect using a monotonic millisecond clock.
    // Unsigned subtraction keeps elapsed-time calculation safe across millis() rollover.
    void update(std::uint32_t nowMs);

    const LightingConfig& config() const;
    const LightingFrame& frame() const;
    RgbColor pwmColor() const;

private:
    LightingConfig config_;
    std::uint32_t effectStartedAtMs_;
    LightingFrame frame_;
};

}  // namespace core
}  // namespace smart_heart
