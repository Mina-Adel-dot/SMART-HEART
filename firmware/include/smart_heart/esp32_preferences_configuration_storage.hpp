#pragma once

#include "smart_heart/device_configuration.hpp"

#include <Preferences.h>

namespace smart_heart {
namespace platform {

// Stores non-secret device preferences in one versioned NVS blob.
// Device credentials and PIN verifiers are intentionally not stored here.
class Esp32PreferencesConfigurationStorage : public core::IDeviceConfigurationStorage {
public:
    Esp32PreferencesConfigurationStorage();

    core::DeviceConfigurationStorageStatus load(
        core::DeviceConfigurationRecord& record) override;
    core::DeviceConfigurationStorageStatus save(
        const core::DeviceConfigurationRecord& record) override;

private:
    Preferences preferences_;
};

}  // namespace platform
}  // namespace smart_heart
