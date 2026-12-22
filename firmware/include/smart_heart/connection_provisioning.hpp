#pragma once

#include "smart_heart/device_connection_config.hpp"

namespace smart_heart {
namespace core {

// A production implementation must use authenticated, encrypted-at-rest
// storage and an atomic generation/commit strategy. Plain Preferences storage
// must not implement this interface or report AuthenticatedReady.
class IProtectedDeviceConnectionStore {
public:
    virtual ~IProtectedDeviceConnectionStore() {}
    virtual ConnectionStorageStatus save(
        const DeviceConnectionConfig& config) = 0;
    virtual ConnectionStorageStatus load(
        DeviceConnectionConfig& config) = 0;
};

enum class ConnectionProvisioningResult {
    Ready,
    SecurityLifecycleNotVerified,
    InvalidConfiguration,
    StorageWriteFailed,
    StorageReadbackFailed,
    StorageReadbackMismatch
};

// Coordinates validation, protected-store commit, authenticated readback,
// and the existing fail-closed readiness policy. This is not a USB/serial
// provisioning transport and does not implement encryption or key management.
ConnectionProvisioningResult provisionDeviceConnection(
    const DeviceConnectionConfig& candidate,
    SecurityLifecycleStatus lifecycleStatus,
    IProtectedDeviceConnectionStore& store);

}  // namespace core
}  // namespace smart_heart
