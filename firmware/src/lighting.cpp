#include "smart_heart/lighting.hpp"

#include <cmath>

namespace smart_heart {
namespace core {

RgbColor colorForPreset(HeartColorPreset preset) {
    switch (preset) {
        case HeartColorPreset::RubyRed:
            return {190, 18, 38};
        case HeartColorPreset::SoftPink:
            return {255, 92, 145};
        case HeartColorPreset::Violet:
            return {142, 68, 190};
        case HeartColorPreset::WarmWhite:
            return {255, 214, 170};
        case HeartColorPreset::Gold:
            return {212, 160, 55};
    }

    return {190, 18, 38};
}

LightingFrame evaluateLighting(const LightingConfig& config, std::uint32_t elapsedMs) {
    const RgbColor color = colorForPreset(config.color);

    switch (config.effect) {
        case LightingEffect::Off:
            return {color, 0.0f};

        case LightingEffect::Solid:
            return {color, 1.0f};

        case LightingEffect::Breathing: {
            const std::uint32_t period =
                config.periodMs == 0 ? kDefaultBreathingPeriodMs : config.periodMs;
            const std::uint32_t phaseMs = elapsedMs % period;
            const double phase = static_cast<double>(phaseMs) / static_cast<double>(period);
            const double wave = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * phase);
            const float brightness = static_cast<float>(
                kMinimumBreathingBrightness +
                (1.0 - kMinimumBreathingBrightness) * wave);
            return {color, brightness};
        }
    }

    return {color, 0.0f};
}

}  // namespace core
}  // namespace smart_heart
