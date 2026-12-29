#pragma once

#include "smart_heart/connection_provisioning.hpp"

namespace smart_heart {
namespace platform {

// Uses the default NVS partition only when ESP-IDF reports both hardware
// Flash Encryption and NVS encryption as active. It never enables encryption,
// generates keys, changes eFuses, erases partitions, or formats storage.
class Esp32EncryptedNvsDeviceConnectionStore final
    : public core::IProtectedDeviceConnectionStore {
public:
    core::ConnectionStorageStatus save(
        const core::DeviceConnectionConfig& config) override;
    core::ConnectionStorageStatus load(
        core::DeviceConnectionConfig& config) override;

private:
    bool protectedNvsReady() const;
};

}  // namespace platform
}  // namespace smart_heart
