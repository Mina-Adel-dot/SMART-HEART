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
    const RgbColor color = config.useCustomColor
        ? config.customColor : colorForPreset(config.color);
    const float maximumBrightness =
        static_cast<float>(config.brightnessPercent > 100 ? 100 : config.brightnessPercent) / 100.0f;

    switch (config.effect) {
        case LightingEffect::Off:
            return {color, 0.0f};

        case LightingEffect::Solid:
            return {color, maximumBrightness};

        case LightingEffect::Breathing: {
            const std::uint32_t period =
                config.periodMs == 0 ? kDefaultBreathingPeriodMs : config.periodMs;
            const std::uint32_t phaseMs = elapsedMs % period;
            const double phase = static_cast<double>(phaseMs) / static_cast<double>(period);
            const double wave = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * phase);
            const float minimum = kMinimumBreathingBrightness * maximumBrightness;
            const float brightness = static_cast<float>(
                minimum + (maximumBrightness - minimum) * wave);
            return {color, brightness};
        }

        case LightingEffect::Pulse: {
            const std::uint32_t period =
                config.periodMs == 0 ? kDefaultBreathingPeriodMs : config.periodMs;
            const std::uint32_t phaseMs = elapsedMs % period;
            const double phase = static_cast<double>(phaseMs) / static_cast<double>(period);
            const double wave = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * phase);
            const double pulse = wave * wave * wave * wave;
            const float minimum = 0.02f * maximumBrightness;
            const float brightness = static_cast<float>(
                minimum + (maximumBrightness - minimum) * pulse);
            return {color, brightness};
        }
    }

    return {color, 0.0f};
}

RgbColor toPwmColor(const LightingFrame& frame) {
    float brightness = frame.brightness;

    // Treat negative values and NaN as off; cap values above full brightness.
    if (!(brightness > 0.0f)) {
        brightness = 0.0f;
    } else if (brightness > 1.0f) {
        brightness = 1.0f;
    }

    const auto scaleChannel = [brightness](std::uint8_t channel) {
        return static_cast<std::uint8_t>(
            std::lround(static_cast<float>(channel) * brightness));
    };

    return {
        scaleChannel(frame.color.red),
        scaleChannel(frame.color.green),
        scaleChannel(frame.color.blue)
    };
}

}  // namespace core
}  // namespace smart_heart
