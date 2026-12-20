#pragma once

#include <cstdint>

namespace smart_heart {
namespace core {

enum class LightingEffect {
    Off,
    Solid,
    Breathing,
    Pulse
};

enum class HeartColorPreset {
    RubyRed,
    SoftPink,
    Violet,
    WarmWhite,
    Gold
};

struct RgbColor {
    std::uint8_t red;
    std::uint8_t green;
    std::uint8_t blue;
};

struct LightingConfig {
    LightingEffect effect = LightingEffect::Off;
    HeartColorPreset color = HeartColorPreset::RubyRed;
    std::uint32_t periodMs = 3000;
    bool useCustomColor = false;
    RgbColor customColor = {220, 12, 48};
    std::uint8_t brightnessPercent = 100;
};

struct LightingFrame {
    RgbColor color;
    float brightness;
};

constexpr std::uint32_t kDefaultBreathingPeriodMs = 3000;
constexpr float kMinimumBreathingBrightness = 0.08f;

RgbColor colorForPreset(HeartColorPreset preset);
LightingFrame evaluateLighting(const LightingConfig& config, std::uint32_t elapsedMs);

// Convert a lighting frame into 8-bit RGB PWM channel levels (0-255).
RgbColor toPwmColor(const LightingFrame& frame);

}  // namespace core
}  // namespace smart_heart
