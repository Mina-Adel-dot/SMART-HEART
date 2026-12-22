#include "smart_heart/device_configuration.hpp"

namespace smart_heart {
namespace core {

bool isQuietHoursActive(const DeviceConfiguration& configuration,
                        std::uint16_t currentMinute) {
    if (!configuration.quietHoursEnabled || currentMinute >= 1440) return false;
    const std::uint16_t start = configuration.quietHoursStartMinute;
    const std::uint16_t end = configuration.quietHoursEndMinute;
    if (start == end) return false;
    if (start < end) return currentMinute >= start && currentMinute < end;
    return currentMinute >= start || currentMinute < end;
}

bool isValidDeviceConfiguration(const DeviceConfiguration& configuration) {
    return static_cast<unsigned int>(configuration.colorMode) <=
               static_cast<unsigned int>(DeviceColorMode::Custom) &&
           static_cast<unsigned int>(configuration.preset) <=
               static_cast<unsigned int>(DeviceColorPreset::WarmWhite) &&
           configuration.brightness <= 100 &&
           static_cast<unsigned int>(configuration.effect) <=
               static_cast<unsigned int>(DeviceLightingEffect::Pulse) &&
           configuration.periodMs >= 500 && configuration.periodMs <= 10000 &&
           configuration.quietHoursStartMinute < 1440 &&
           configuration.quietHoursEndMinute < 1440;
}

bool areEqualDeviceConfigurations(
    const DeviceConfiguration& left,
    const DeviceConfiguration& right) {
    return left.colorMode == right.colorMode &&
           left.preset == right.preset &&
           left.red == right.red &&
           left.green == right.green &&
           left.blue == right.blue &&
           left.brightness == right.brightness &&
           left.effect == right.effect &&
           left.periodMs == right.periodMs &&
           left.ambientEnabled == right.ambientEnabled &&
           left.quietHoursEnabled == right.quietHoursEnabled &&
           left.quietHoursStartMinute == right.quietHoursStartMinute &&
           left.quietHoursEndMinute == right.quietHoursEndMinute &&
           left.privacyPinEnabled == right.privacyPinEnabled &&
           left.hideSecretMessagePreviews == right.hideSecretMessagePreviews;
}

DeviceConfigurationManager::DeviceConfigurationManager(
    IDeviceConfigurationStorage& storage)
    : storage_(storage),
      record_(),
      state_(DeviceConfigurationState::NotInitialized) {}

DeviceConfigurationState DeviceConfigurationManager::initialize() {
    DeviceConfigurationRecord loaded;
    const DeviceConfigurationStorageStatus status = storage_.load(loaded);

    if (status == DeviceConfigurationStorageStatus::NotFound) {
        record_ = DeviceConfigurationRecord();
        state_ = DeviceConfigurationState::Ready;
        return state_;
    }
    if (status == DeviceConfigurationStorageStatus::CorruptData) {
        state_ = DeviceConfigurationState::RecoveryRequired;
        return state_;
    }
    if (status != DeviceConfigurationStorageStatus::Ok) {
        state_ = DeviceConfigurationState::StorageFailure;
        return state_;
    }
    if (!isValidDeviceConfiguration(loaded.configuration)) {
        state_ = DeviceConfigurationState::RecoveryRequired;
        return state_;
    }

    record_ = loaded;
    state_ = DeviceConfigurationState::Ready;
    return state_;
}

DeviceConfigurationApplyStatus DeviceConfigurationManager::apply(
    std::uint32_t version,
    const DeviceConfiguration& configuration) {
    if (state_ != DeviceConfigurationState::Ready) {
        return DeviceConfigurationApplyStatus::NotReady;
    }
    if (!isValidDeviceConfiguration(configuration)) {
        return DeviceConfigurationApplyStatus::InvalidConfiguration;
    }
    if (version < record_.version) {
        return DeviceConfigurationApplyStatus::StaleVersion;
    }
    if (version == record_.version) {
        return areEqualDeviceConfigurations(record_.configuration, configuration)
            ? DeviceConfigurationApplyStatus::Duplicate
            : DeviceConfigurationApplyStatus::VersionConflict;
    }

    DeviceConfigurationRecord candidate;
    candidate.version = version;
    candidate.configuration = configuration;
    if (storage_.save(candidate) != DeviceConfigurationStorageStatus::Ok) {
        return DeviceConfigurationApplyStatus::StorageFailure;
    }

    record_ = candidate;
    return DeviceConfigurationApplyStatus::Applied;
}

DeviceConfigurationState DeviceConfigurationManager::state() const {
    return state_;
}

std::uint32_t DeviceConfigurationManager::version() const {
    return record_.version;
}

const DeviceConfiguration& DeviceConfigurationManager::configuration() const {
    return record_.configuration;
}

}  // namespace core
}  // namespace smart_heart
