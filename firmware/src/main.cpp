#include <Arduino.h>

#include "smart_heart/device_configuration.hpp"
#include "smart_heart/esp32_preferences_configuration_storage.hpp"
#include "smart_heart/esp32_preferences_outbox_storage.hpp"
#include "smart_heart/littlefs_archive_storage.hpp"
#include "smart_heart/littlefs_archive_storage.hpp"
#include "smart_heart/lighting_controller.hpp"
#include "smart_heart/quick_action_queue.hpp"
#include "smart_heart/persistent_message_store.hpp"
#include "smart_heart/persistent_message_store.hpp"

namespace smart_heart {
namespace {

core::LightingController lightingController;
platform::Esp32PreferencesConfigurationStorage configurationStorage;
core::DeviceConfigurationManager configurationManager(configurationStorage);
platform::Esp32PreferencesOutboxStorage outboxStorage;
core::QuickActionQueue quickActionQueue(outboxStorage);
platform::LittleFsArchiveStorage archiveStorage;
core::PersistentMessageStore messageStore(archiveStorage);
platform::LittleFsArchiveStorage archiveStorage;
core::PersistentMessageStore messageStore(archiveStorage);
std::uint32_t lastLightingReportAtMs = 0;

void initializeMessageArchive() {
    if (!archiveStorage.begin()) {
        Serial.println("Message archive: LittleFS mount failed; automatic format is disabled");
        return;
    }

    const core::PersistentMessageStoreState state = messageStore.initialize();
    switch (state) {
        case core::PersistentMessageStoreState::Ready:
            Serial.print("Message archive: restored records ");
            Serial.println(static_cast<unsigned int>(messageStore.archive().size()));
            break;
        case core::PersistentMessageStoreState::RecoveryRequired:
            Serial.println("Message archive: integrity failure; stored slots preserved");
            break;
        case core::PersistentMessageStoreState::StorageFailure:
            Serial.println("Message archive: read failure; stored slots preserved");
            break;
        case core::PersistentMessageStoreState::NotInitialized:
        default:
            Serial.println("Message archive: initialization incomplete");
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

    const core::QuickActionQueueStatus queueState = quickActionQueue.load();
    if (queueState == core::QuickActionQueueStatus::Ok) {
        Serial.print("Quick-action outbox: restored pending items ");
        Serial.println(static_cast<unsigned int>(quickActionQueue.size()));
    } else if (queueState == core::QuickActionQueueStatus::CorruptData) {
        Serial.println("Quick-action outbox: corrupt data preserved; manual recovery required");
    } else {
        Serial.println("Quick-action outbox: storage unavailable");
    }

    initializeMessageArchive();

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
    if (configurationState == core::DeviceConfigurationState::Ready) {
        const core::DeviceConfiguration& config = configurationManager.configuration();
        switch (config.effect) {
            case core::DeviceLightingEffect::Steady:
                initialLighting.effect = core::LightingEffect::Solid;
                break;
            case core::DeviceLightingEffect::Breathing:
                initialLighting.effect = core::LightingEffect::Breathing;
                break;
            case core::DeviceLightingEffect::Pulse:
                initialLighting.effect = core::LightingEffect::Pulse;
                break;
        }
        switch (config.preset) {
            case core::DeviceColorPreset::RubyRed:
                initialLighting.color = core::HeartColorPreset::RubyRed;
                break;
            case core::DeviceColorPreset::Rose:
                initialLighting.color = core::HeartColorPreset::SoftPink;
                break;
            case core::DeviceColorPreset::Violet:
                initialLighting.color = core::HeartColorPreset::Violet;
                break;
            case core::DeviceColorPreset::WarmWhite:
                initialLighting.color = core::HeartColorPreset::WarmWhite;
                break;
        }
        initialLighting.useCustomColor = config.colorMode == core::DeviceColorMode::Custom;
        initialLighting.customColor = {config.red, config.green, config.blue};
        initialLighting.brightnessPercent = config.brightness;
        initialLighting.periodMs = config.periodMs;
    } else {
        initialLighting.effect = core::LightingEffect::Breathing;
        initialLighting.color = core::HeartColorPreset::RubyRed;
        initialLighting.periodMs = core::kDefaultBreathingPeriodMs;
    }
    lightingController.setConfig(initialLighting, millis());

    Serial.println("Lighting runtime: settings-driven preview enabled");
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
