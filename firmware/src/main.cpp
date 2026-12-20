#include <Arduino.h>

#include "smart_heart/device_configuration.hpp"
#include "smart_heart/device_ui_session.hpp"
#include "smart_heart/esp32_preferences_configuration_storage.hpp"
#include "smart_heart/esp32_preferences_outbox_storage.hpp"
#include "smart_heart/esp32_quick_action_metadata_provider.hpp"
#include "smart_heart/esp32_websocket_transport.hpp"
#include "smart_heart/littlefs_archive_storage.hpp"
#include "smart_heart/lighting_controller.hpp"
#include "smart_heart/persistent_message_store.hpp"
#include "smart_heart/quick_action_queue.hpp"
#include "smart_heart/quick_action_runtime_coordinator.hpp"
#include "smart_heart/quick_action_ui_bridge.hpp"

namespace smart_heart {
namespace {

core::LightingController lightingController;
platform::Esp32PreferencesConfigurationStorage configurationStorage;
core::DeviceConfigurationManager configurationManager(configurationStorage);
platform::Esp32PreferencesOutboxStorage outboxStorage;
core::QuickActionQueue quickActionQueue(outboxStorage);
platform::Esp32WebSocketTransport websocketTransport;
core::QuickActionOutbox quickActionOutbox(quickActionQueue, websocketTransport);
platform::Esp32QuickActionMetadataProvider metadataProvider;
ui::QuickActionUiBridge quickActionUiBridge(quickActionOutbox);
ui::DeviceUiSession deviceUiSession;
runtime::QuickActionRuntimeCoordinator quickActionRuntime(
    deviceUiSession, metadataProvider, quickActionUiBridge, quickActionOutbox);
platform::LittleFsArchiveStorage archiveStorage;
core::PersistentMessageStore messageStore(archiveStorage);
std::uint32_t lastLightingReportAtMs = 0;
std::uint32_t lastRuntimeReportAtMs = 0;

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
    if (nowMs - lastLightingReportAtMs < kReportIntervalMs) return;

    lastLightingReportAtMs = nowMs;
    const core::RgbColor color = lightingController.pwmColor();

    Serial.print("Lighting preview | R: ");
    Serial.print(color.red);
    Serial.print(" G: ");
    Serial.print(color.green);
    Serial.print(" B: ");
    Serial.println(color.blue);
}

void serviceQuickActionRuntime(std::uint32_t nowMs) {
    // The UI session emits typed actions. Trusted metadata is generated only
    // after NVS identity provisioning and SNTP synchronization are available.
    const runtime::QuickActionRuntimeStatus actionStatus =
        quickActionRuntime.processPendingUiAction();

    if (actionStatus == runtime::QuickActionRuntimeStatus::MetadataUnavailable) {
        Serial.println("Quick-action runtime: trusted device identity/UTC unavailable; action not queued");
    } else if (actionStatus == runtime::QuickActionRuntimeStatus::Enqueued) {
        Serial.println("Quick-action runtime: action durably queued");
    } else if (actionStatus == runtime::QuickActionRuntimeStatus::QueueRejected) {
        Serial.println("Quick-action runtime: queue rejected action");
    }

    // A successful WebSocket send is not an acceptance. The durable event is
    // retained until DeviceProtocolDispatcher validates Cloud's matching ACK.
    websocketTransport.loop();
    const runtime::QuickActionRuntimeStatus dispatchStatus =
        quickActionRuntime.dispatchPending(websocketTransport.isConnected());
    if (dispatchStatus == runtime::QuickActionRuntimeStatus::DispatchFailed &&
        nowMs - lastRuntimeReportAtMs >= 5000) {
        lastRuntimeReportAtMs = nowMs;
        Serial.println("Quick-action runtime: dispatch failed; durable item retained");
    }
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

    Serial.println("Quick-action runtime: UI -> trusted metadata -> durable outbox orchestrated");
    Serial.println("Network session remains fail-closed until secure Wi-Fi/device provisioning is implemented");
    Serial.println("Physical display/touch and RGB GPIO remain disabled pending verified board pinout");
}

void update() {
    const std::uint32_t nowMs = millis();
    lightingController.update(nowMs);
    serviceQuickActionRuntime(nowMs);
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
