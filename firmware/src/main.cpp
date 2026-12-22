#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <esp_sntp.h>

#include <cstdio>
#include <ctime>
#include <memory>
#include <string>

#include "smart_heart/device_configuration.hpp"
#include "smart_heart/device_protocol_dispatcher.hpp"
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
core::IncomingMessageHandler incomingMessageHandler(messageStore, websocketTransport);
std::unique_ptr<core::DeviceProtocolDispatcher> protocolDispatcher;
std::uint32_t lastLightingReportAtMs = 0;
std::uint32_t lastRuntimeReportAtMs = 0;


bool initializeWifi() {
    WiFi.mode(WIFI_STA);
    WiFi.persistent(true);
    WiFi.setAutoReconnect(true);

    const uint64_t chipId = ESP.getEfuseMac();
    char setupPassword[11] = {};
    std::snprintf(
        setupPassword,
        sizeof(setupPassword),
        "SH%08lX",
        static_cast<unsigned long>(chipId & 0xFFFFFFFFULL));

    Serial.println("Wi-Fi setup: starting");
    Serial.println("Connect your phone to SMART-HEART-SETUP");
    Serial.print("Temporary setup password: ");
    Serial.println(setupPassword);

    WiFiManager wifiManager;
    wifiManager.setConfigPortalTimeout(180);
    wifiManager.setConnectTimeout(20);

    const bool connected =
        wifiManager.autoConnect("SMART-HEART-SETUP", setupPassword);

    if (!connected || WiFi.status() != WL_CONNECTED) {
        Serial.println("Wi-Fi setup: not connected; Cloud remains disabled");
        return false;
    }

    Serial.println("Wi-Fi: connected");
    Serial.print("Local IP: ");
    Serial.println(WiFi.localIP());

    // Start asynchronous UTC synchronization for trusted message timestamps.
    configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
    Serial.println("Clock: UTC synchronization requested");

    return true;
}
bool readProvisionedDeviceId(std::string& deviceId) {
    Preferences preferences;
    if (!preferences.begin("sh_identity", true)) return false;
    const std::string candidate = preferences.getString("device_id", "").c_str();
    preferences.end();
    if (candidate.empty() || !core::isValidDeviceId(candidate)) return false;
    deviceId = candidate;
    return true;
}

bool trustedUtcTimestamp(std::string& output) {
    if (esp_sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED) return false;
    const std::time_t now = std::time(nullptr);
    if (now < 1767225600) return false;

    std::tm utc = {};
    if (gmtime_r(&now, &utc) == nullptr) return false;
    char value[21] = {};
    const int written = std::snprintf(
        value, sizeof(value), "%04d-%02d-%02dT%02d:%02d:%02dZ",
        utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
        utc.tm_hour, utc.tm_min, utc.tm_sec);
    if (written != 20) return false;
    output.assign(value, 20);
    return true;
}

void handleWebSocketEvent(WStype_t type, std::uint8_t* payload, std::size_t length) {
    if (type == WStype_CONNECTED) {
        Serial.println("Cloud WebSocket: authenticated TLS session connected");
        return;
    }
    if (type == WStype_DISCONNECTED) {
        Serial.println("Cloud WebSocket: disconnected; outbox retained");
        return;
    }
    if (type != WStype_TEXT || payload == nullptr ||
        length == 0 || length > 8192) return;

    if (!protocolDispatcher) {
        Serial.println("Cloud frame ignored: provisioned device identity unavailable");
        return;
    }

    std::string receivedAt;
    if (!trustedUtcTimestamp(receivedAt)) {
        Serial.println("Cloud frame deferred: trusted UTC clock unavailable");
        return;
    }

    const std::string frame(reinterpret_cast<const char*>(payload), length);
    const core::DeviceFrameStatus status =
        protocolDispatcher->handleFrame(frame, receivedAt);
    if (status == core::DeviceFrameStatus::MessagePersistedAckPending) {
        Serial.println("Cloud message persisted; ACK pending transport retry");
    } else if (status == core::DeviceFrameStatus::MessageRejected) {
        Serial.println("Cloud message rejected; no acceptance ACK sent");
    } else if (status == core::DeviceFrameStatus::QueueUpdateFailed) {
        Serial.println("Quick-action ACK could not update durable outbox");
    } else if (status == core::DeviceFrameStatus::InvalidFrame ||
               status == core::DeviceFrameStatus::InvalidJson ||
               status == core::DeviceFrameStatus::WrongDevice) {
        Serial.println("Cloud frame rejected by protocol validation");
    }
}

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
        quickActionRuntime.processPendingUiAction(nowMs);

    if (actionStatus == runtime::QuickActionRuntimeStatus::Enqueued) {
        Serial.println("Quick-action runtime: action durably queued");
    } else if ((actionStatus == runtime::QuickActionRuntimeStatus::MetadataUnavailable ||
                actionStatus == runtime::QuickActionRuntimeStatus::QueueRejected) &&
               nowMs - lastRuntimeReportAtMs >= 5000) {
        lastRuntimeReportAtMs = nowMs;
        Serial.println(actionStatus == runtime::QuickActionRuntimeStatus::MetadataUnavailable
            ? "Quick-action runtime: trusted identity/UTC unavailable; action retained"
            : "Quick-action runtime: queue rejected action; action retained");
    }

    // A successful WebSocket send is not an acceptance. The durable event is
    // retained until DeviceProtocolDispatcher validates Cloud's matching ACK.
    websocketTransport.loop();
    const runtime::QuickActionRuntimeStatus dispatchStatus =
        quickActionRuntime.dispatchPending(websocketTransport.isConnected(), nowMs);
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

    initializeWifi();

    websocketTransport.onEvent(handleWebSocketEvent);
    std::string provisionedDeviceId;
    if (readProvisionedDeviceId(provisionedDeviceId)) {
        protocolDispatcher.reset(new core::DeviceProtocolDispatcher(
            provisionedDeviceId, incomingMessageHandler,
            quickActionOutbox, &configurationManager));
        Serial.println("Cloud protocol dispatcher: inbound messages/config and strict ACK handling ready");
    } else {
        Serial.println("Cloud protocol dispatcher: waiting for provisioned device identity");
    }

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
    Serial.println("Network session remains fail-closed until secure Wi-Fi/device credentials and CA provisioning are implemented");
    Serial.println("Physical display/touch and RGB GPIO remain disabled pending verified board pinout");
}

void update() {
    constexpr std::uint32_t kLightingUpdateIntervalMs = 20;

    static std::uint32_t lastLightingUpdateAtMs = 0;

    const std::uint32_t nowMs = millis();

    if (nowMs - lastLightingUpdateAtMs >= kLightingUpdateIntervalMs) {
        lastLightingUpdateAtMs = nowMs;
        lightingController.update(nowMs);
    }

    // Keep runtime services responsive on every loop iteration.
    serviceQuickActionRuntime(nowMs);

    // Diagnostic output remains rate-limited independently.
    reportLightingPreview(nowMs);
}

}  // namespace smart_heart

void setup() {
    smart_heart::initialize();
}
void loop() {
    smart_heart::update();
    delay(1);
}