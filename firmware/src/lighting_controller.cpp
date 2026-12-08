#include "smart_heart/lighting_controller.hpp"

namespace smart_heart {
namespace core {

LightingController::LightingController(const LightingConfig& config)
    : config_(config),
      effectStartedAtMs_(0),
      frame_(evaluateLighting(config_, 0)) {}

void LightingController::setConfig(const LightingConfig& config, std::uint32_t nowMs) {
    config_ = config;
    effectStartedAtMs_ = nowMs;
    frame_ = evaluateLighting(config_, 0);
}

void LightingController::update(std::uint32_t nowMs) {
    const std::uint32_t elapsedMs = nowMs - effectStartedAtMs_;
    frame_ = evaluateLighting(config_, elapsedMs);
}

const LightingConfig& LightingController::config() const {
    return config_;
}

const LightingFrame& LightingController::frame() const {
    return frame_;
}

RgbColor LightingController::pwmColor() const {
    return toPwmColor(frame_);
}

}  // namespace core
}  // namespace smart_heart
