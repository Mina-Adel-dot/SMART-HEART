#pragma once

#include "smart_heart/device_connection_config.hpp"

namespace smart_heart {
namespace core {

// A production implementation must use protected, encrypted-at-rest storage
// and an atomic generation/commit strategy. Plain Preferences storage must
// not implement this interface or report ProtectedReady.
class IProtectedDeviceConnectionStore {
public:
    virtual ~IProtectedDeviceConnectionStore() {}
    virtual ConnectionStorageStatus save(
        const DeviceConnectionConfig& config) = 0;
    virtual ConnectionStorageStatus load(
        DeviceConnectionConfig& config) = 0;
};

// Provisioning material must arrive over a channel that provides both peer
// authentication and confidentiality. USB attachment and CRC32 are not,
// by themselves, proof of either property.
enum class ProvisioningChannelSecurityStatus {
    Untrusted,
    AuthenticatedAndConfidential
};

enum class ConnectionProvisioningResult {
    Ready,
    ProvisioningChannelNotSecure,
    SecurityLifecycleNotVerified,
    InvalidConfiguration,
    StorageWriteFailed,
    StorageReadbackFailed,
    StorageReadbackMismatch
};

// Coordinates channel-security gating, validation, protected-store commit,
// protected readback, and fail-closed readiness. This is not a USB/serial
// transport and does not implement encryption, authentication, or key management.
ConnectionProvisioningResult provisionDeviceConnection(
    const DeviceConnectionConfig& candidate,
    SecurityLifecycleStatus lifecycleStatus,
    ProvisioningChannelSecurityStatus channelSecurityStatus,
    IProtectedDeviceConnectionStore& store);

}  // namespace core
}  // namespace smart_heart
