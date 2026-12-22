#include "smart_heart/esp32_cyd_rgb_indicator.hpp"

#include <Arduino.h>

namespace smart_heart {
namespace platform {
namespace {

constexpr int kRedPin = 4;
constexpr int kGreenPin = 16;
constexpr int kBluePin = 17;
constexpr std::uint8_t kPwmMaximum = 255;

std::uint8_t activeLowDuty(std::uint8_t intensity) {
    return static_cast<std::uint8_t>(kPwmMaximum - intensity);
}

}  // namespace

void Esp32CydRgbIndicator::begin() {
    pinMode(kRedPin, OUTPUT);
    pinMode(kGreenPin, OUTPUT);
    pinMode(kBluePin, OUTPUT);
    analogWriteResolution(kRedPin, 8);
    analogWriteResolution(kGreenPin, 8);
    analogWriteResolution(kBluePin, 8);
    turnOff();
}

void Esp32CydRgbIndicator::write(core::RgbColor color) {
    analogWrite(kRedPin, activeLowDuty(color.red));
    analogWrite(kGreenPin, activeLowDuty(color.green));
    analogWrite(kBluePin, activeLowDuty(color.blue));
}

void Esp32CydRgbIndicator::turnOff() {
    analogWrite(kRedPin, kPwmMaximum);
    analogWrite(kGreenPin, kPwmMaximum);
    analogWrite(kBluePin, kPwmMaximum);
}

}  // namespace platform
}  // namespace smart_heart
