#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_sntp.h>

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <memory>
#include <string>

#include "smart_heart/device_configuration.hpp"
#include "smart_heart/device_protocol_dispatcher.hpp"
#include "smart_heart/device_ui_session.hpp"
#include "smart_heart/esp32_preferences_configuration_storage.hpp"
#include "smart_heart/esp32_preferences_outbox_storage.hpp"
#include "smart_heart/esp32_preferences_touch_calibration_storage.hpp"
#include "smart_heart/esp32_quick_action_metadata_provider.hpp"
#include "smart_heart/esp32_cyd_display_surface.hpp"
#include "smart_heart/esp32_cyd_rgb_indicator.hpp"
#include "smart_heart/esp32_websocket_transport.hpp"
#include "smart_heart/esp32_encrypted_nvs_device_connection_store.hpp"
#include "smart_heart/esp32_device_media_command_handler.hpp"
#include "smart_heart/esp32_sd_archive_storage.hpp"
#include "smart_heart/esp32_mobile_setup_portal.hpp"
#include "smart_heart/littlefs_archive_storage.hpp"
#include "smart_heart/archive_storage.hpp"

#include <vector>
#include "smart_heart/lighting_controller.hpp"
#include "smart_heart/persistent_message_store.hpp"
#include "smart_heart/quick_action_queue.hpp"
#include "smart_heart/quick_action_runtime_coordinator.hpp"
#include "smart_heart/quick_action_ui_bridge.hpp"
#include "smart_heart/touch_calibration_wizard.hpp"

namespace smart_heart {
namespace {

core::LightingController lightingController;
core::LightingConfig activeLightingConfig;
platform::Esp32CydDisplaySurface displaySurface;
platform::Esp32CydRgbIndicator rgbIndicator;
platform::Esp32PreferencesTouchCalibrationStorage touchCalibrationStorage;
ui::TouchCalibrationWizard touchCalibrationWizard;
ui::TouchCalibration touchCalibration{};
bool displayReady = false;
bool touchCalibrated = false;
bool calibrationSaveFailed = false;
bool awaitingCalibrationRelease = false;
bool lastTouchPressed = false;
ui::TouchPressDebouncer calibrationTouchDebouncer(40);
ui::TouchPressDebouncer mediaDismissDebouncer(40);
bool lightingConfigApplied = false;
bool lastQuietHoursActive = false;
std::uint32_t appliedConfigurationVersion = 0;
std::uint32_t lastUiRenderAtMs = 0;
std::uint32_t lastCalibrationTapAtMs = 0;
std::uint32_t lastRgbUpdateAtMs = 0;
std::uint32_t lastConfigurationPolicyAtMs = 0;
platform::Esp32PreferencesConfigurationStorage configurationStorage;
core::DeviceConfigurationManager configurationManager(configurationStorage);
platform::Esp32PreferencesOutboxStorage outboxStorage;
core::QuickActionQueue quickActionQueue(outboxStorage);
platform::Esp32WebSocketTransport websocketTransport;
platform::Esp32EncryptedNvsDeviceConnectionStore connectionStore;
platform::Esp32MobileSetupPortal mobileSetupPortal;
bool mobileSetupMode = false;
core::DeviceConnectionConfig runtimeConnectionConfig;
std::unique_ptr<platform::Esp32DeviceMediaCommandHandler> mediaCommandHandler;
core::QuickActionOutbox quickActionOutbox(quickActionQueue, websocketTransport);
platform::Esp32QuickActionMetadataProvider metadataProvider;
ui::QuickActionUiBridge quickActionUiBridge(quickActionOutbox);
ui::DeviceUiSession deviceUiSession;
runtime::QuickActionRuntimeCoordinator quickActionRuntime(
    deviceUiSession, metadataProvider, quickActionUiBridge, quickActionOutbox);
// Prefer the physically verified microSD slot for the durable message archive.
// LittleFS remains mounted as a non-destructive fallback and migration source.
class RuntimeArchiveStorage final : public core::IArchiveStorage {
public:
    bool begin() {
        littleFsReady_ = littleFs_.begin();
        sdReady_ = sd_.begin();

        if (sdReady_) {
            active_ = &sd_;
            if (littleFsReady_) {
                std::vector<std::uint8_t> sdBytes;
                const core::StorageStatus sdStatus = sd_.read(sdBytes);
                if (sdStatus == core::StorageStatus::NotFound) {
                    std::vector<std::uint8_t> legacyBytes;
                    const core::StorageStatus legacyStatus = littleFs_.read(legacyBytes);
                    if (legacyStatus == core::StorageStatus::Ok) {
                        if (sd_.write(legacyBytes) != core::StorageStatus::Ok) {
                            active_ = &littleFs_;
                            return true;
                        }
                        std::vector<std::uint8_t> verified;
                        if (sd_.read(verified) != core::StorageStatus::Ok ||
                            verified != legacyBytes) {
                            active_ = &littleFs_;
                            return true;
                        }
                    }
                } else if (sdStatus == core::StorageStatus::IoError) {
                    // Preserve a damaged SD archive for recovery; use the
                    // legacy store without deleting or formatting either one.
                    active_ = &littleFs_;
                }
            }
            return true;
        }

        if (littleFsReady_) {
            active_ = &littleFs_;
            return true;
        }
        return false;
    }

    core::StorageStatus read(std::vector<std::uint8_t>& data) override {
        return active_ ? active_->read(data) : core::StorageStatus::IoError;
    }

    core::StorageStatus write(const std::vector<std::uint8_t>& data) override {
        return active_ ? active_->write(data) : core::StorageStatus::IoError;
    }

    core::StorageStatus clear() override {
        return active_ ? active_->clear() : core::StorageStatus::IoError;
    }

    bool usingSdCard() const { return active_ == &sd_; }

private:
    platform::LittleFsArchiveStorage littleFs_;
    platform::Esp32SdArchiveStorage sd_;
    core::IArchiveStorage* active_ = nullptr;
    bool littleFsReady_ = false;
    bool sdReady_ = false;
};

void synchronizeLightingPolicy(std::uint32_t nowMs, bool force = false);

class IncomingMessageLightingObserver final : public core::IIncomingMessageObserver {
public:
    void onMessagePersisted(const core::Message& message) override {
        const std::uint32_t nowMs = millis();
        synchronizeLightingPolicy(nowMs, true);
        lightingController.notifyIncomingMessage(message.eventId, nowMs);
    }
};

RuntimeArchiveStorage archiveStorage;
core::PersistentMessageStore messageStore(archiveStorage);
IncomingMessageLightingObserver incomingMessageLightingObserver;
core::IncomingMessageHandler incomingMessageHandler(
    messageStore, websocketTransport, &incomingMessageLightingObserver);
std::unique_ptr<core::DeviceProtocolDispatcher> protocolDispatcher;
std::string runtimeDeviceId;
std::uint32_t lastLightingReportAtMs = 0;
std::uint32_t lastRuntimeReportAtMs = 0;
bool protectedNetworkConfigured = false;
bool websocketStarted = false;
std::uint32_t lastWebSocketStartAttemptAtMs = 0;


ui::TextSpan textSpan(const char* value) {
    if (value == nullptr) return {};
    return {value, static_cast<std::uint16_t>(std::strlen(value))};
}

bool localMinuteOfDay(std::uint16_t& minuteOfDay) {
    if (esp_sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED) return false;
    const std::time_t now = std::time(nullptr);
    if (now < 1767225600) return false;

    std::tm local = {};
    if (localtime_r(&now, &local) == nullptr) return false;
    minuteOfDay = static_cast<std::uint16_t>(local.tm_hour * 60 + local.tm_min);
    return true;
}

bool isQuietHoursActive(const core::DeviceConfiguration& config) {
    if (!config.quietHoursEnabled) return false;

    std::uint16_t currentMinute = 0;
    // If quiet hours are enabled but trusted time is unavailable, fail safe by
    // keeping ambient lighting off until the local schedule can be evaluated.
    if (!localMinuteOfDay(currentMinute)) return true;

    return core::isQuietHoursActive(config, currentMinute);
}

core::LightingConfig makeLightingConfig(
    const core::DeviceConfiguration& config, bool quietHoursActive) {
    core::LightingConfig lighting;
    switch (config.effect) {
        case core::DeviceLightingEffect::Steady:
            lighting.effect = core::LightingEffect::Solid;
            break;
        case core::DeviceLightingEffect::Breathing:
            lighting.effect = core::LightingEffect::Breathing;
            break;
        case core::DeviceLightingEffect::Pulse:
            lighting.effect = core::LightingEffect::Pulse;
            break;
    }
    switch (config.preset) {
        case core::DeviceColorPreset::RubyRed:
            lighting.color = core::HeartColorPreset::RubyRed;
            break;
        case core::DeviceColorPreset::Rose:
            lighting.color = core::HeartColorPreset::SoftPink;
            break;
        case core::DeviceColorPreset::Violet:
            lighting.color = core::HeartColorPreset::Violet;
            break;
        case core::DeviceColorPreset::WarmWhite:
            lighting.color = core::HeartColorPreset::WarmWhite;
            break;
    }
    lighting.useCustomColor = config.colorMode == core::DeviceColorMode::Custom;
    lighting.customColor = {config.red, config.green, config.blue};
    lighting.brightnessPercent = config.brightness;
    lighting.periodMs = config.periodMs;

    if (!config.ambientEnabled || quietHoursActive) {
        lighting.effect = core::LightingEffect::Off;
    }
    return lighting;
}

void synchronizeLightingPolicy(std::uint32_t nowMs, bool force) {
    constexpr std::uint32_t kPolicyRefreshIntervalMs = 1000;
    const bool ready = configurationManager.state() == core::DeviceConfigurationState::Ready;
    const bool versionChanged = ready && configurationManager.version() != appliedConfigurationVersion;
    if (!force && lightingConfigApplied && !versionChanged &&
        nowMs - lastConfigurationPolicyAtMs < kPolicyRefreshIntervalMs) {
        return;
    }
    lastConfigurationPolicyAtMs = nowMs;

    if (!ready) {
        if (!lightingConfigApplied) {
            activeLightingConfig = core::LightingConfig();
            activeLightingConfig.effect = core::LightingEffect::Breathing;
            activeLightingConfig.color = core::HeartColorPreset::RubyRed;
            activeLightingConfig.periodMs = core::kDefaultBreathingPeriodMs;
            lightingController.setConfig(activeLightingConfig, nowMs);
            lightingController.setNotificationAllowed(true, nowMs);
            lightingConfigApplied = true;
            appliedConfigurationVersion = 0;
            lastQuietHoursActive = false;
        }
        return;
    }

    const core::DeviceConfiguration& config = configurationManager.configuration();
    const bool quietHoursActive = isQuietHoursActive(config);
    const std::uint32_t version = configurationManager.version();
    if (!lightingConfigApplied || version != appliedConfigurationVersion ||
        quietHoursActive != lastQuietHoursActive) {
        activeLightingConfig = makeLightingConfig(config, quietHoursActive);
        lightingController.setConfig(activeLightingConfig, nowMs);
        lightingController.setNotificationAllowed(
            config.ambientEnabled && !quietHoursActive && config.brightness > 0, nowMs);
        appliedConfigurationVersion = version;
        lastQuietHoursActive = quietHoursActive;
        lightingConfigApplied = true;
    }
}

void renderTouchCalibrationScreen(bool touchAvailable) {
    if (!displayReady) return;
    displaySurface.beginFrame(ui::color::kBackground);
    displaySurface.drawText(14, 42, textSpan("Touch calibration"),
                            ui::color::kText, 2);

    if (!touchAvailable) {
        displaySurface.drawText(14, 88, textSpan("XPT2046 unavailable"),
                                ui::color::kWarning, 1);
        displaySurface.drawText(14, 108, textSpan("Check touch connection"),
                                ui::color::kMuted, 1);
        displaySurface.endFrame();
        return;
    }

    if (calibrationSaveFailed) {
        displaySurface.drawText(14, 88, textSpan("Calibration save failed"),
                                ui::color::kWarning, 1);
        displaySurface.drawText(14, 108, textSpan("Tap to retry setup"),
                                ui::color::kMuted, 1);
        displaySurface.endFrame();
        return;
    }

    if (touchCalibrationWizard.status() ==
        ui::TouchCalibrationWizardStatus::InvalidCalibration) {
        displaySurface.drawText(14, 88, textSpan("Calibration invalid"),
                                ui::color::kWarning, 1);
        displaySurface.drawText(14, 108, textSpan("Tap to restart"),
                                ui::color::kMuted, 1);
        displaySurface.endFrame();
        return;
    }

    char progress[24] = {};
    std::snprintf(progress, sizeof(progress), "Tap target %u of 4",
        static_cast<unsigned int>(touchCalibrationWizard.completedPoints() + 1));
    displaySurface.drawText(14, 88, textSpan(progress), ui::color::kMuted, 1);

    const ui::Point target = touchCalibrationWizard.target();
    displaySurface.fillRect({target.x - 2, target.y - 14, 4, 28},
                            ui::color::kAccent);
    displaySurface.fillRect({target.x - 14, target.y - 2, 28, 4},
                            ui::color::kAccent);
    displaySurface.endFrame();
}

void renderMobileSetupScreen() {
    if (!displayReady || !mobileSetupPortal.isActive()) return;
    displaySurface.beginFrame(0x0000);
    displaySurface.drawText(12, 16, textSpan("CONNECT SMART HEART"), 0xFFFF, 2);
    displaySurface.drawText(12, 52, textSpan("1. Open Wi-Fi on your phone"), 0xFFFF, 1);
    displaySurface.drawText(12, 76, textSpan("2. Join this network:"), 0xFFFF, 1);
    displaySurface.drawText(12, 98, textSpan(mobileSetupPortal.ssid().c_str()), 0x07FF, 2);
    displaySurface.drawText(12, 132, textSpan("Wi-Fi password:"), 0xFFFF, 1);
    displaySurface.drawText(12, 152, textSpan(mobileSetupPortal.passphrase().c_str()), 0xFFE0, 2);
    displaySurface.drawText(12, 184, textSpan("Then open http://192.168.4.1"), 0xFFFF, 1);
    displaySurface.drawText(12, 210, textSpan("Secure setup is being prepared"), 0xF81F, 1);
    displaySurface.endFrame();
}

void serviceTouchAndDisplay(std::uint32_t nowMs) {
    if (!displayReady || mobileSetupMode) return;

    ui::RawTouchPoint raw{};
    std::uint16_t pressure = 0;
    const bool pressed = displaySurface.readTouch(raw, pressure);

    if (!displaySurface.isTouchReady()) {
        if (nowMs - lastUiRenderAtMs >= 1000) {
            renderTouchCalibrationScreen(false);
            lastUiRenderAtMs = nowMs;
        }
        return;
    }

    if (mediaCommandHandler && mediaCommandHandler->isShowingMedia()) {
        const bool galleryStateChanged = mediaDismissDebouncer.update(pressed, nowMs);
        if (galleryStateChanged && mediaDismissDebouncer.isPressed()) {
            mediaCommandHandler->dismissMedia();
            lastUiRenderAtMs = 0;
        }
        lastTouchPressed = pressed;
        return;
    }

    if (!touchCalibrated) {
        // Resistive touch can chatter around contact edges. Require a stable
        // 40 ms press edge before accepting one calibration tap.
        const bool calibrationStateChanged =
            calibrationTouchDebouncer.update(pressed, nowMs);
        const bool calibrationPressed = calibrationTouchDebouncer.isPressed();
        if (calibrationStateChanged && calibrationPressed &&
            nowMs - lastCalibrationTapAtMs >= 150) {
            lastCalibrationTapAtMs = nowMs;
            const ui::TouchCalibrationWizardStatus current =
                touchCalibrationWizard.status();

            if (current == ui::TouchCalibrationWizardStatus::InvalidCalibration ||
                calibrationSaveFailed) {
                touchCalibrationWizard.start();
                calibrationSaveFailed = false;
            } else if (current != ui::TouchCalibrationWizardStatus::Complete) {
                const ui::TouchCalibrationWizardStatus status =
                    touchCalibrationWizard.submit(raw);
                if (status == ui::TouchCalibrationWizardStatus::Complete) {
                    ui::TouchCalibration candidate{};
                    if (touchCalibrationWizard.calibration(candidate) &&
                        touchCalibrationStorage.save(candidate)) {
                        touchCalibration = candidate;
                        touchCalibrated = true;
                        awaitingCalibrationRelease = true;
                        Serial.println("Touch calibration: validated and saved to NVS");
                    } else {
                        calibrationSaveFailed = true;
                        Serial.println("Touch calibration: NVS save failed; retry required");
                    }
                }
            }
        }

        if (nowMs - lastUiRenderAtMs >= 250) {
            renderTouchCalibrationScreen(true);
            lastUiRenderAtMs = nowMs;
        }
        return;
    }

    if (awaitingCalibrationRelease) {
        if (!pressed) {
            awaitingCalibrationRelease = false;
            lastTouchPressed = false;
        }
        return;
    }

    deviceUiSession.updateTouch(pressed, raw, touchCalibration, nowMs);
    if (deviceUiSession.takeGalleryOpenRequest()) {
        if (!mediaCommandHandler || !mediaCommandHandler->showGalleryItem(0)) {
            Serial.println("Photo gallery: no saved JPEG files available");
        }
    }
    const std::int8_t galleryDelta = deviceUiSession.takeGalleryDelta();
    if (galleryDelta != 0 && mediaCommandHandler) {
        const std::size_t count = mediaCommandHandler->galleryCount();
        if (count > 0) {
            const std::size_t current = mediaCommandHandler->galleryIndex();
            const std::size_t next = galleryDelta < 0
                ? (current + count - 1) % count
                : (current + 1) % count;
            if (!mediaCommandHandler->showGalleryItem(next)) {
                Serial.println("Photo gallery: unable to render selected file");
            }
        }
    }
    lastTouchPressed = pressed;

    if (nowMs - lastUiRenderAtMs >= 200) {
        char clock[6] = "--:--";
        if (esp_sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
            const std::time_t now = std::time(nullptr);
            std::tm local = {};
            if (now >= 1767225600 && localtime_r(&now, &local) != nullptr) {
                std::snprintf(clock, sizeof(clock), "%02d:%02d",
                    local.tm_hour, local.tm_min);
            }
        }
        std::uint16_t galleryCount = 0;
        std::uint16_t galleryIndex = 0;
        if (mediaCommandHandler &&
            deviceUiSession.navigation().currentScreen() == ui::Screen::Gallery) {
            const std::size_t count = mediaCommandHandler->galleryCount();
            galleryCount = static_cast<std::uint16_t>(
                count > 65535U ? 65535U : count);
            galleryIndex = static_cast<std::uint16_t>(
                mediaCommandHandler->galleryIndex() > 65535U
                    ? 65535U : mediaCommandHandler->galleryIndex());
        }
        deviceUiSession.render(messageStore.archive(), activeLightingConfig,
            websocketTransport.isConnected(), textSpan(clock), displaySurface,
            galleryCount, galleryIndex);
        lastUiRenderAtMs = nowMs;
    }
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
        Serial.println("Message archive: SD and LittleFS unavailable; no format attempted");
        return;
    }

    Serial.println(archiveStorage.usingSdCard()
        ? "Message archive: microSD active; LittleFS retained as migration backup"
        : "Message archive: LittleFS fallback active; SD unavailable or requires recovery");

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

const char* lightingEffectName(core::LightingEffect effect) {
    switch (effect) {
        case core::LightingEffect::Off: return "off";
        case core::LightingEffect::Solid: return "solid";
        case core::LightingEffect::Breathing: return "breathing";
        case core::LightingEffect::Pulse: return "pulse";
        default: return "unknown";
    }
}

void reportLightingPreview(std::uint32_t nowMs) {
    constexpr std::uint32_t kReportIntervalMs = 1000;
    if (nowMs - lastLightingReportAtMs < kReportIntervalMs) return;

    lastLightingReportAtMs = nowMs;
    const core::RgbColor color = lightingController.pwmColor();

    Serial.print("Lighting PWM output | R: ");
    Serial.print(color.red);
    Serial.print(" G: ");
    Serial.print(color.green);
    Serial.print(" B: ");
    Serial.println(color.blue);

    // This is PWM command telemetry, not optical feedback from a sensor.
    // Keep reporting dormant until the authenticated session is actually live.
    if (!websocketTransport.isConnected() || runtimeDeviceId.empty() ||
        esp_sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED) {
        return;
    }

    const std::time_t utcNow = std::time(nullptr);
    if (utcNow < 1767225600) return;
    std::tm utc = {};
    if (gmtime_r(&utcNow, &utc) == nullptr) return;

    char reportedAt[25] = {};
    if (std::strftime(reportedAt, sizeof(reportedAt), "%Y-%m-%dT%H:%M:%SZ", &utc) == 0) return;

    const core::LightingConfig& config = lightingController.config();
    char frame[512] = {};
    const int length = std::snprintf(
        frame, sizeof(frame),
        "{\"type\":\"lighting.status\",\"payload\":{"
        "\"schemaVersion\":1,\"deviceId\":\"%s\",\"reportedAt\":\"%s\","
        "\"output\":{\"red\":%u,\"green\":%u,\"blue\":%u},"
        "\"effect\":\"%s\",\"brightnessPercent\":%u}}",
        runtimeDeviceId.c_str(), reportedAt,
        static_cast<unsigned int>(color.red),
        static_cast<unsigned int>(color.green),
        static_cast<unsigned int>(color.blue),
        lightingEffectName(config.effect),
        static_cast<unsigned int>(config.brightnessPercent));
    if (length <= 0 || static_cast<std::size_t>(length) >= sizeof(frame)) return;

    if (quickActionOutbox.sendFrame(std::string(frame, static_cast<std::size_t>(length)))) {
        Serial.println("Lighting telemetry: status frame sent");
    }
}

void startProtectedNetwork() {
    if (runtimeConnectionConfig.wifiSsid.empty() ||
        runtimeConnectionConfig.wifiPassword.empty()) {
        Serial.println("Wi-Fi: protected credentials incomplete; startup refused");
        return;
    }

    // Prevent Arduino Wi-Fi helpers from copying credentials into ordinary,
    // unencrypted Preferences/NVS storage.
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(runtimeConnectionConfig.wifiSsid.c_str(),
               runtimeConnectionConfig.wifiPassword.c_str());
    configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
    protectedNetworkConfigured = true;
    Serial.println("Wi-Fi: station startup requested from protected credentials");
}

void serviceProtectedNetwork(std::uint32_t nowMs) {
    if (!protectedNetworkConfigured || WiFi.status() != WL_CONNECTED ||
        esp_sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED) {
        return;
    }

    constexpr std::uint32_t kWebSocketStartRetryMs = 10000;
    if (websocketStarted ||
        nowMs - lastWebSocketStartAttemptAtMs < kWebSocketStartRetryMs) {
        return;
    }
    lastWebSocketStartAttemptAtMs = nowMs;

    // The transport uses the provisioned root CA and bearer token only.
    // Its own reconnect/heartbeat loop handles subsequent link interruptions.
    websocketStarted = websocketTransport.begin(runtimeConnectionConfig);
    if (websocketStarted) {
        Serial.println("Cloud transport: verified-CA WebSocket startup enabled");
    } else {
        Serial.println("Cloud transport: configuration rejected; retry remains gated");
    }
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
    // Egypt local time: EET (UTC+2), with the seasonal EEST transition.
    // UTC timestamps for protocol events continue to use gmtime_r().
    setenv("TZ", "EET-2EEST,M4.5.5/0,M10.5.4/24", 1);
    tzset();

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

    websocketTransport.onEvent(handleWebSocketEvent);
    const core::ConnectionStorageStatus connectionStatus =
        connectionStore.load(runtimeConnectionConfig);
    if (connectionStatus == core::ConnectionStorageStatus::ProtectedReady &&
        runtimeConnectionConfig.isValid()) {
        runtimeDeviceId = runtimeConnectionConfig.deviceId;
        if (archiveStorage.usingSdCard()) {
            mediaCommandHandler.reset(new platform::Esp32DeviceMediaCommandHandler(
                runtimeConnectionConfig, SD, displaySurface));
            Serial.println("Media command handler: protected credentials + mounted SD available");
        } else {
            Serial.println("Media command handler: deferred; verified SD filesystem is unavailable");
        }
        protocolDispatcher.reset(new core::DeviceProtocolDispatcher(
            runtimeDeviceId, incomingMessageHandler, quickActionOutbox,
            &configurationManager, mediaCommandHandler.get()));
        Serial.println("Cloud protocol dispatcher: protected device identity loaded");
        startProtectedNetwork();
    } else {
        mobileSetupMode = core::mayEnterFirstTimeProvisioning(connectionStatus);
        if (mobileSetupMode) {
            Serial.println("Device is not provisioned; first-time setup may start");
        } else {
            switch (connectionStatus) {
                case core::ConnectionStorageStatus::ProtectedReady:
                    Serial.println("Protected connection record invalid; recovery required");
                    break;
                case core::ConnectionStorageStatus::IntegrityFailure:
                    Serial.println("Protected credential integrity failure; recovery required");
                    break;
                case core::ConnectionStorageStatus::UnsupportedSchema:
                    Serial.println("Protected credential schema unsupported; recovery required");
                    break;
                case core::ConnectionStorageStatus::IoFailure:
                    Serial.println("Protected credential storage unavailable; recovery required");
                    break;
                case core::ConnectionStorageStatus::NotProvisioned:
                default:
                    Serial.println("Protected credential state unknown; recovery required");
                    break;
            }
        }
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

    synchronizeLightingPolicy(millis());

    rgbIndicator.begin();
    displayReady = displaySurface.begin();
    if (displayReady) {
        if (displaySurface.isTouchReady()) {
            if (touchCalibrationStorage.load(touchCalibration)) {
                touchCalibrated = true;
                Serial.println("Touch calibration: restored validated NVS record");
            } else {
                touchCalibrationWizard.start();
                Serial.println("Touch calibration: setup required; no guessed defaults used");
            }
        } else {
            Serial.println("Touch calibration: XPT2046 initialization failed");
        }
    } else {
        Serial.println("Display adapter: ILI9341 initialization failed");
    }

    if (mobileSetupMode && displayReady) {
        if (mobileSetupPortal.begin()) {
            Serial.println("Mobile setup portal: temporary WPA2 access point started");
            renderMobileSetupScreen();
        } else {
            Serial.println("Mobile setup portal: could not start; secure setup remains unavailable");
        }
    }

    Serial.println("Quick-action runtime: UI -> trusted metadata -> durable outbox orchestrated");
    Serial.println(protectedNetworkConfigured
        ? "Network session: protected Wi-Fi startup enabled; TLS waits for trusted time"
        : "Network session remains fail-closed: protected Wi-Fi/device credentials unavailable");
    Serial.println("CYD display/touch adapter initialization attempted; physical panel and touch behavior remain unverified");
    Serial.println("RGB output drives only the onboard active-low indicator; external LED array remains separate");
}

void update() {
    const std::uint32_t nowMs = millis();
    mobileSetupPortal.loop();
    serviceProtectedNetwork(nowMs);
    serviceQuickActionRuntime(nowMs);
    synchronizeLightingPolicy(nowMs);
    lightingController.update(nowMs);
    serviceTouchAndDisplay(nowMs);

    constexpr std::uint32_t kRgbRefreshIntervalMs = 20;
    if (nowMs - lastRgbUpdateAtMs >= kRgbRefreshIntervalMs) {
        rgbIndicator.write(lightingController.pwmColor());
        lastRgbUpdateAtMs = nowMs;
    }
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
