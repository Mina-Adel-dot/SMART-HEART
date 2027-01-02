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
    // An Off ambient configuration must suppress incoming-message cues.
    assert(!controller.notifyIncomingMessage(
        "11111111-1111-4111-8111-111111111111", 500));
    assert(!controller.isMessageCueActive());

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

    // Subtle incoming-message cue gently swells and returns cleanly to ambient.
    const std::string firstEvent = "22222222-2222-4222-8222-222222222222";
    assert(controller.notifyIncomingMessage(firstEvent, 5000));
    assert(controller.isMessageCueActive());
    // At t=0 of the cue, raised-cosine bell is 0 so there is no abrupt jump.
    assert(controller.frame().brightness == kMinimumBreathingBrightness);

    controller.update(5000 + kIncomingMessageCueDurationMs / 2);
    assert(controller.isMessageCueActive());
    const LightingFrame peakFrame = controller.frame();
    assert(peakFrame.brightness > kMinimumBreathingBrightness);
    assert(peakFrame.brightness <= 1.0f);
    assert(peakFrame.color.green > 18);

    // Duplicate eventId must never replay the cue, even after completion.
    controller.update(5000 + kIncomingMessageCueDurationMs);
    assert(!controller.isMessageCueActive());
    assert(!controller.notifyIncomingMessage(firstEvent, 9000));
    assert(!controller.isMessageCueActive());

    // After the cue completes, the ambient configuration remains intact.
    controller.update(9000);
    assert(controller.frame().brightness == kMinimumBreathingBrightness);
    const RgbColor expectedTrough = toPwmColor(evaluateLighting(config, 8000));
    assert(controller.pwmColor().red == expectedTrough.red &&
           controller.pwmColor().green == expectedTrough.green &&
           controller.pwmColor().blue == expectedTrough.blue);
    controller.update(11000);
    assert(controller.pwmColor().red == 190 &&
           controller.pwmColor().green == 18 &&
           controller.pwmColor().blue == 38);

    // Quiet hours / disabled notification policy must suppress cues and cancel active ones.
    controller.setNotificationAllowed(false, 10000);
    const std::string quietEvent = "33333333-3333-4333-8333-333333333333";
    assert(!controller.notifyIncomingMessage(quietEvent, 10100));
    assert(!controller.isMessageCueActive());
    // Re-enabling policy later must not retroactively play the quiet-hours event.
    controller.setNotificationAllowed(true, 10200);
    assert(!controller.isMessageCueActive());
    assert(!controller.notifyIncomingMessage(quietEvent, 10300));

    // Mid-cue quiet hours activation cancels the active cue immediately.
    const std::string interruptedEvent = "44444444-4444-4444-8444-444444444444";
    assert(controller.notifyIncomingMessage(interruptedEvent, 11000));
    assert(controller.isMessageCueActive());
    controller.setNotificationAllowed(false, 11200);
    assert(!controller.isMessageCueActive());
    controller.setNotificationAllowed(true, 11500);

    // Config change during an active cue updates and preserves the new config.
    const std::string configChangeEvent = "55555555-5555-4555-8555-555555555555";
    assert(controller.notifyIncomingMessage(configChangeEvent, 12000));
    assert(controller.isMessageCueActive());
    LightingConfig updatedConfig;
    updatedConfig.effect = LightingEffect::Solid;
    updatedConfig.color = HeartColorPreset::Violet;
    updatedConfig.brightnessPercent = 80;
    controller.setConfig(updatedConfig, 12400);
    assert(controller.isMessageCueActive());
    assert(controller.config().color == HeartColorPreset::Violet);
    assert(controller.config().brightnessPercent == 80);

    // Once the cue ends, the new Violet configuration remains active without revert.
    controller.update(12000 + kIncomingMessageCueDurationMs);
    assert(!controller.isMessageCueActive());
    pwm = controller.pwmColor();
    const RgbColor expectedViolet = toPwmColor(evaluateLighting(updatedConfig, 0));
    assert(pwm.red == expectedViolet.red &&
           pwm.green == expectedViolet.green &&
           pwm.blue == expectedViolet.blue);

    // Changing configuration to Off during a cue suppresses the cue cleanly.
    const std::string offDuringCueEvent = "66666666-6666-4666-8666-666666666666";
    assert(controller.notifyIncomingMessage(offDuringCueEvent, 15000));
    assert(controller.isMessageCueActive());
    LightingConfig offConfig;
    offConfig.effect = LightingEffect::Off;
    controller.setConfig(offConfig, 15200);
    assert(!controller.isMessageCueActive());
    pwm = controller.pwmColor();
    assert(pwm.red == 0 && pwm.green == 0 && pwm.blue == 0);

    // Changing configuration restarts the effect phase at the supplied time.
    config.effect = LightingEffect::Solid;
    config.color = HeartColorPreset::WarmWhite;
    controller.setConfig(config, 16000);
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
