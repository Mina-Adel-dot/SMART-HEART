#pragma once

#include <cstdint>

namespace smart_heart {
namespace core {

enum class DeviceColorMode { Preset, Custom };
enum class DeviceColorPreset { RubyRed, Rose, Violet, WarmWhite };
enum class DeviceLightingEffect { Steady, Breathing, Pulse };

struct DeviceConfiguration {
    DeviceColorMode colorMode = DeviceColorMode::Preset;
    DeviceColorPreset preset = DeviceColorPreset::RubyRed;
    std::uint8_t red = 220;
    std::uint8_t green = 12;
    std::uint8_t blue = 48;
    std::uint8_t brightness = 70;
    DeviceLightingEffect effect = DeviceLightingEffect::Breathing;
    std::uint32_t periodMs = 2400;

    bool ambientEnabled = true;
    bool quietHoursEnabled = false;
    std::uint16_t quietHoursStartMinute = 22U * 60U;
    std::uint16_t quietHoursEndMinute = 7U * 60U;

    bool privacyPinEnabled = false;
    bool hideSecretMessagePreviews = true;
};

struct DeviceConfigurationRecord {
    std::uint32_t version = 0;
    DeviceConfiguration configuration;
};

enum class DeviceConfigurationStorageStatus { Ok, NotFound, IoError, CorruptData };

class IDeviceConfigurationStorage {
public:
    virtual ~IDeviceConfigurationStorage() {}
    virtual DeviceConfigurationStorageStatus load(DeviceConfigurationRecord& record) = 0;
    virtual DeviceConfigurationStorageStatus save(const DeviceConfigurationRecord& record) = 0;
};

enum class DeviceConfigurationState {
    NotInitialized,
    Ready,
    RecoveryRequired,
    StorageFailure
};

enum class DeviceConfigurationApplyStatus {
    Applied,
    Duplicate,
    StaleVersion,
    VersionConflict,
    InvalidConfiguration,
    StorageFailure,
    NotReady
};

bool isValidDeviceConfiguration(const DeviceConfiguration& configuration);
// currentMinute is local wall-clock minutes after midnight (0..1439).
bool isQuietHoursActive(const DeviceConfiguration& configuration,
                        std::uint16_t currentMinute);
bool areEqualDeviceConfigurations(
    const DeviceConfiguration& left,
    const DeviceConfiguration& right);

class DeviceConfigurationManager {
public:
    explicit DeviceConfigurationManager(IDeviceConfigurationStorage& storage);

    DeviceConfigurationState initialize();
    DeviceConfigurationApplyStatus apply(
        std::uint32_t version,
        const DeviceConfiguration& configuration);

    DeviceConfigurationState state() const;
    std::uint32_t version() const;
    const DeviceConfiguration& configuration() const;

private:
    IDeviceConfigurationStorage& storage_;
    DeviceConfigurationRecord record_;
    DeviceConfigurationState state_;
};

}  // namespace core
}  // namespace smart_heart
