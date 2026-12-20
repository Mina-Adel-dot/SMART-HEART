#include <Arduino.h>

#include "smart_heart/device_configuration.hpp"
#include "smart_heart/esp32_preferences_configuration_storage.hpp"
#include "smart_heart/lighting_controller.hpp"

namespace smart_heart {
namespace {

core::LightingController lightingController;
platform::Esp32PreferencesConfigurationStorage configurationStorage;
core::DeviceConfigurationManager configurationManager(configurationStorage);
std::uint32_t lastLightingReportAtMs = 0;

void reportLightingPreview(std::uint32_t nowMs) {
    constexpr std::uint32_t kReportIntervalMs = 1000;
    if (nowMs - lastLightingReportAtMs < kReportIntervalMs) {
        return;
    }

    lastLightingReportAtMs = nowMs;
    const core::RgbColor color = lightingController.pwmColor();

    Serial.print("Lighting preview | R: ");
    Serial.print(color.red);
    Serial.print(" G: ");
    Serial.print(color.green);
    Serial.print(" B: ");
    Serial.println(color.blue);
}

}  // namespace

void initialize() {
    Serial.begin(115200);
    delay(100);
    Serial.println();
    Serial.println("SMART HEART firmware booting");
    Serial.println("Board profile: ESP32-2432S024R CYD; hardware outputs pending verification");

    const core::DeviceConfigurationState configurationState =
        configurationManager.initialize();
    if (configurationState == core::DeviceConfigurationState::Ready) {
        Serial.print("Device configuration: loaded version ");
        Serial.println(static_cast<unsigned long>(configurationManager.version()));
    } else if (configurationState == core::DeviceConfigurationState::RecoveryRequired) {
        Serial.println("Device configuration: invalid NVS record; defaults not written");
    } else {
        Serial.println("Device configuration: NVS read failure");
    }

    core::LightingConfig initialLighting;
    initialLighting.effect = core::LightingEffect::Breathing;
    initialLighting.color = core::HeartColorPreset::RubyRed;
    initialLighting.periodMs = core::kDefaultBreathingPeriodMs;
    lightingController.setConfig(initialLighting, millis());

    Serial.println("Lighting runtime: RubyRed breathing preview enabled");
    Serial.println("RGB GPIO output is not enabled until the LED driver and pinout are verified");
}

void update() {
    const std::uint32_t nowMs = millis();
    lightingController.update(nowMs);
    reportLightingPreview(nowMs);
}

}  // namespace smart_heart

void setup() {
    smart_heart::initialize();
}

void loop() {
    smart_heart::update();
    yield();
}
