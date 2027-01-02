#include "smart_heart/connection_provisioning.hpp"

namespace smart_heart {
namespace core {
namespace {

bool sameConnectionConfig(
    const DeviceConnectionConfig& left,
    const DeviceConnectionConfig& right) {
    return left.wifiSsid == right.wifiSsid &&
           left.wifiPassword == right.wifiPassword &&
           left.host == right.host &&
           left.port == right.port &&
           left.deviceId == right.deviceId &&
           left.deviceToken == right.deviceToken &&
           left.rootCaPem == right.rootCaPem;
}

}  // namespace

bool mayEnterFirstTimeProvisioning(ConnectionStorageStatus storageStatus) {
    return storageStatus == ConnectionStorageStatus::NotProvisioned;
}

ConnectionProvisioningResult provisionDeviceConnection(
    const DeviceConnectionConfig& candidate,
    SecurityLifecycleStatus lifecycleStatus,
    ProvisioningChannelSecurityStatus channelSecurityStatus,
    IProtectedDeviceConnectionStore& store) {
    // Reject an untrusted transport before any validation or storage activity.
    if (channelSecurityStatus !=
        ProvisioningChannelSecurityStatus::AuthenticatedAndConfidential) {
        return ConnectionProvisioningResult::ProvisioningChannelNotSecure;
    }

    // Check lifecycle before writes: no writes on an unverified device.
    if (lifecycleStatus != SecurityLifecycleStatus::Verified) {
        return ConnectionProvisioningResult::SecurityLifecycleNotVerified;
    }
    if (!candidate.isValid()) {
        return ConnectionProvisioningResult::InvalidConfiguration;
    }

    // The store contract requires atomic commit semantics. A backend must
    // return ProtectedReady only after its protected write is committed.
    if (store.save(candidate) != ConnectionStorageStatus::ProtectedReady) {
        return ConnectionProvisioningResult::StorageWriteFailed;
    }

    DeviceConnectionConfig persisted;
    if (store.load(persisted) != ConnectionStorageStatus::ProtectedReady) {
        return ConnectionProvisioningResult::StorageReadbackFailed;
    }
    if (!persisted.isValid() || !sameConnectionConfig(candidate, persisted)) {
        return ConnectionProvisioningResult::StorageReadbackMismatch;
    }

    if (evaluateConnectionReadiness(
            persisted,
            ConnectionStorageStatus::ProtectedReady,
            lifecycleStatus) != ConnectionReadinessStatus::Ready) {
        return ConnectionProvisioningResult::StorageReadbackFailed;
    }

    return ConnectionProvisioningResult::Ready;
}

}  // namespace core
}  // namespace smart_heart
