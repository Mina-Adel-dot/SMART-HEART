#include "smart_heart/device_configuration.hpp"

#include <cassert>

using namespace smart_heart::core;

namespace {

class MemoryConfigurationStorage : public IDeviceConfigurationStorage {
public:
    bool exists = false;
    bool failRead = false;
    bool failWrite = false;
    DeviceConfigurationRecord record;

    DeviceConfigurationStorageStatus load(DeviceConfigurationRecord& output) override {
        if (failRead) return DeviceConfigurationStorageStatus::IoError;
        if (!exists) return DeviceConfigurationStorageStatus::NotFound;
        output = record;
        return DeviceConfigurationStorageStatus::Ok;
    }

    DeviceConfigurationStorageStatus save(const DeviceConfigurationRecord& input) override {
        if (failWrite) return DeviceConfigurationStorageStatus::IoError;
        record = input;
        exists = true;
        return DeviceConfigurationStorageStatus::Ok;
    }
};

}  // namespace

int main() {
    DeviceConfiguration schedule;
    schedule.quietHoursEnabled = true;
    schedule.quietHoursStartMinute = 22U * 60U;
    schedule.quietHoursEndMinute = 7U * 60U;
    assert(isQuietHoursActive(schedule, 22U * 60U));
    assert(isQuietHoursActive(schedule, 23U * 60U + 59U));
    assert(isQuietHoursActive(schedule, 0));
    assert(isQuietHoursActive(schedule, 6U * 60U + 59U));
    assert(!isQuietHoursActive(schedule, 7U * 60U));
    assert(!isQuietHoursActive(schedule, 21U * 60U + 59U));
    assert(!isQuietHoursActive(schedule, 1440));

    schedule.quietHoursStartMinute = 9U * 60U;
    schedule.quietHoursEndMinute = 17U * 60U;
    assert(isQuietHoursActive(schedule, 9U * 60U));
    assert(isQuietHoursActive(schedule, 16U * 60U + 59U));
    assert(!isQuietHoursActive(schedule, 17U * 60U));
    assert(!isQuietHoursActive(schedule, 8U * 60U + 59U));

    schedule.quietHoursStartMinute = 12U * 60U;
    schedule.quietHoursEndMinute = 12U * 60U;
    assert(!isQuietHoursActive(schedule, 12U * 60U));
    schedule.quietHoursEnabled = false;
    assert(!isQuietHoursActive(schedule, 12U * 60U));

    MemoryConfigurationStorage storage;
    DeviceConfigurationManager manager(storage);
    assert(manager.state() == DeviceConfigurationState::NotInitialized);
    assert(manager.initialize() == DeviceConfigurationState::Ready);
    assert(manager.version() == 0);

    DeviceConfiguration custom;
    custom.colorMode = DeviceColorMode::Custom;
    custom.red = 255;
    custom.green = 64;
    custom.blue = 128;
    custom.brightness = 55;
    custom.effect = DeviceLightingEffect::Pulse;
    custom.periodMs = 1800;
    custom.ambientEnabled = true;
    custom.quietHoursEnabled = true;
    custom.quietHoursStartMinute = 23U * 60U;
    custom.quietHoursEndMinute = 7U * 60U + 30U;
    custom.hideSecretMessagePreviews = true;

    assert(manager.apply(1, custom) == DeviceConfigurationApplyStatus::Applied);
    assert(manager.version() == 1);
    assert(areEqualDeviceConfigurations(manager.configuration(), custom));
    assert(manager.apply(1, custom) == DeviceConfigurationApplyStatus::Duplicate);

    DeviceConfiguration conflicting = custom;
    conflicting.brightness = 56;
    assert(manager.apply(1, conflicting) == DeviceConfigurationApplyStatus::VersionConflict);
    assert(manager.apply(0, custom) == DeviceConfigurationApplyStatus::StaleVersion);

    DeviceConfiguration invalid = custom;
    invalid.periodMs = 100;
    assert(manager.apply(2, invalid) == DeviceConfigurationApplyStatus::InvalidConfiguration);
    assert(manager.version() == 1);

    storage.failWrite = true;
    assert(manager.apply(2, conflicting) == DeviceConfigurationApplyStatus::StorageFailure);
    assert(manager.version() == 1);
    assert(areEqualDeviceConfigurations(manager.configuration(), custom));
    storage.failWrite = false;

    assert(manager.apply(3, conflicting) == DeviceConfigurationApplyStatus::Applied);
    assert(manager.version() == 3);

    DeviceConfigurationManager restored(storage);
    assert(restored.initialize() == DeviceConfigurationState::Ready);
    assert(restored.version() == 3);
    assert(areEqualDeviceConfigurations(restored.configuration(), conflicting));

    storage.record.configuration.periodMs = 200;
    DeviceConfigurationManager corrupt(storage);
    assert(corrupt.initialize() == DeviceConfigurationState::RecoveryRequired);
    assert(corrupt.apply(4, custom) == DeviceConfigurationApplyStatus::NotReady);

    MemoryConfigurationStorage brokenStorage;
    brokenStorage.failRead = true;
    DeviceConfigurationManager broken(brokenStorage);
    assert(broken.initialize() == DeviceConfigurationState::StorageFailure);

    return 0;
}
