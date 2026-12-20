#include "smart_heart/lighting_controller.hpp"

#include <cassert>
#include <cstdint>
#include <limits>

using namespace smart_heart::core;

int main() {
    LightingController controller;

    // The default configuration must keep the output off.
    assert(controller.config().effect == LightingEffect::Off);
    RgbColor pwm = controller.pwmColor();
    assert(pwm.red == 0 && pwm.green == 0 && pwm.blue == 0);

    LightingConfig config;
    config.effect = LightingEffect::Breathing;
    config.color = HeartColorPreset::RubyRed;
    config.periodMs = 4000;

    controller.setConfig(config, 1000);
    assert(controller.frame().brightness == kMinimumBreathingBrightness);

    controller.update(3000);
    assert(controller.frame().brightness > 0.99f);
    pwm = controller.pwmColor();
    assert(pwm.red == 190 && pwm.green == 18 && pwm.blue == 38);

    controller.update(5000);
    assert(controller.frame().brightness == kMinimumBreathingBrightness);

    // Changing configuration restarts the effect phase at the supplied time.
    config.effect = LightingEffect::Solid;
    config.color = HeartColorPreset::WarmWhite;
    controller.setConfig(config, 6000);
    pwm = controller.pwmColor();
    assert(pwm.red == 255 && pwm.green == 214 && pwm.blue == 170);

    // Unsigned elapsed-time subtraction must remain correct across 32-bit rollover.
    config.effect = LightingEffect::Breathing;
    config.periodMs = 4000;
    const std::uint32_t start = std::numeric_limits<std::uint32_t>::max() - 999U;
    controller.setConfig(config, start);
    controller.update(1000U);
    assert(controller.frame().brightness > 0.99f);

    return 0;
}
