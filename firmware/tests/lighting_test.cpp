#include "smart_heart/lighting.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>

using namespace smart_heart::core;

namespace {

bool near(float actual, float expected, float tolerance = 0.0001f) {
    return std::fabs(actual - expected) <= tolerance;
}

}  // namespace

int main() {
    const RgbColor ruby = colorForPreset(HeartColorPreset::RubyRed);
    assert(ruby.red == 190 && ruby.green == 18 && ruby.blue == 38);

    const RgbColor pink = colorForPreset(HeartColorPreset::SoftPink);
    assert(pink.red == 255 && pink.green == 92 && pink.blue == 145);

    LightingConfig config;
    config.color = HeartColorPreset::WarmWhite;
    config.effect = LightingEffect::Off;
    LightingFrame frame = evaluateLighting(config, 1500);
    assert(frame.color.red == 255 && frame.color.green == 214 && frame.color.blue == 170);
    assert(near(frame.brightness, 0.0f));

    RgbColor pwm = toPwmColor(frame);
    assert(pwm.red == 0 && pwm.green == 0 && pwm.blue == 0);

    config.effect = LightingEffect::Solid;
    frame = evaluateLighting(config, 1500);
    assert(near(frame.brightness, 1.0f));

    pwm = toPwmColor(frame);
    assert(pwm.red == 255 && pwm.green == 214 && pwm.blue == 170);

    frame.brightness = 0.5f;
    pwm = toPwmColor(frame);
    assert(pwm.red == 128 && pwm.green == 107 && pwm.blue == 85);

    frame.brightness = -0.25f;
    pwm = toPwmColor(frame);
    assert(pwm.red == 0 && pwm.green == 0 && pwm.blue == 0);

    frame.brightness = 1.5f;
    pwm = toPwmColor(frame);
    assert(pwm.red == 255 && pwm.green == 214 && pwm.blue == 170);

    config.effect = LightingEffect::Breathing;
    config.periodMs = 4000;

    frame = evaluateLighting(config, 0);
    assert(near(frame.brightness, kMinimumBreathingBrightness));

    frame = evaluateLighting(config, 1000);
    assert(near(frame.brightness, 0.54f));

    frame = evaluateLighting(config, 2000);
    assert(near(frame.brightness, 1.0f));

    frame = evaluateLighting(config, 3000);
    assert(near(frame.brightness, 0.54f));

    frame = evaluateLighting(config, 4000);
    assert(near(frame.brightness, kMinimumBreathingBrightness));

    frame = evaluateLighting(config, 5000);
    assert(near(frame.brightness, evaluateLighting(config, 1000).brightness));

    config.periodMs = 0;
    frame = evaluateLighting(config, 1500);
    assert(near(frame.brightness, 1.0f));

    config.effect = LightingEffect::Solid;
    config.useCustomColor = true;
    config.customColor = {200, 100, 50};
    config.brightnessPercent = 50;
    frame = evaluateLighting(config, 0);
    assert(frame.color.red == 200 && frame.color.green == 100 && frame.color.blue == 50);
    assert(near(frame.brightness, 0.5f));
    pwm = toPwmColor(frame);
    assert(pwm.red == 100 && pwm.green == 50 && pwm.blue == 25);

    config.effect = LightingEffect::Pulse;
    config.periodMs = 2000;
    frame = evaluateLighting(config, 0);
    assert(near(frame.brightness, 0.01f));
    frame = evaluateLighting(config, 1000);
    assert(near(frame.brightness, 0.5f));
    config.brightnessPercent = 0;
    frame = evaluateLighting(config, 1000);
    assert(near(frame.brightness, 0.0f));

    return 0;
}
