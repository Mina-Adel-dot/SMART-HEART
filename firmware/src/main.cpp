#include <Arduino.h>

#include "smart_heart/lighting_controller.hpp"
#include "smart_heart/littlefs_archive_storage.hpp"
#include "smart_heart/persistent_message_store.hpp"

namespace smart_heart {
namespace {

core::LightingController lightingController;
platform::LittleFsArchiveStorage archiveStorage;
core::PersistentMessageStore persistentMessageStore(archiveStorage);
std::uint32_t lastLightingReportAtMs = 0;

void initializePersistentStorage() {
    if (!archiveStorage.begin()) {
        Serial.println("Archive storage: mount failed; automatic format is disabled");
        return;
    }

    const core::PersistentMessageStoreState state =
        persistentMessageStore.initialize();

    switch (state) {
        case core::PersistentMessageStoreState::Ready:
            Serial.print("Archive storage: ready; restored messages: ");
            Serial.println(
                static_cast<unsigned int>(persistentMessageStore.archive().size()));
            break;
        case core::PersistentMessageStoreState::RecoveryRequired:
            Serial.println("Archive storage: recovery required; archive preserved");
            break;
        case core::PersistentMessageStoreState::StorageFailure:
            Serial.println("Archive storage: read failure; archive preserved");
            break;
        case core::PersistentMessageStoreState::NotInitialized:
        default:
            Serial.println("Archive storage: initialization incomplete");
            break;
    }
}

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

    initializePersistentStorage();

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
