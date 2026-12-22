#include "smart_heart/connection_provisioning.hpp"

namespace smart_heart {
namespace core {
namespace {

bool sameConnectionConfig(
    const DeviceConnectionConfig& left,
    const DeviceConnectionConfig& right) {
    return left.host == right.host &&
           left.port == right.port &&
           left.deviceId == right.deviceId &&
           left.deviceToken == right.deviceToken &&
           left.rootCaPem == right.rootCaPem;
}

}  // namespace

ConnectionProvisioningResult provisionDeviceConnection(
    const DeviceConnectionConfig& candidate,
    SecurityLifecycleStatus lifecycleStatus,
    IProtectedDeviceConnectionStore& store) {
    // Check lifecycle first: no writes should occur on an unverified device.
    if (lifecycleStatus != SecurityLifecycleStatus::Verified) {
        return ConnectionProvisioningResult::SecurityLifecycleNotVerified;
    }
    if (!candidate.isValid()) {
        return ConnectionProvisioningResult::InvalidConfiguration;
    }

    // The store contract requires atomic commit semantics. A backend must
    // return AuthenticatedReady only after its protected write is committed.
    if (store.save(candidate) != ConnectionStorageStatus::AuthenticatedReady) {
        return ConnectionProvisioningResult::StorageWriteFailed;
    }

    DeviceConnectionConfig persisted;
    if (store.load(persisted) != ConnectionStorageStatus::AuthenticatedReady) {
        return ConnectionProvisioningResult::StorageReadbackFailed;
    }
    if (!persisted.isValid() || !sameConnectionConfig(candidate, persisted)) {
        return ConnectionProvisioningResult::StorageReadbackMismatch;
    }

    if (evaluateConnectionReadiness(
            persisted,
            ConnectionStorageStatus::AuthenticatedReady,
            lifecycleStatus) != ConnectionReadinessStatus::Ready) {
        return ConnectionProvisioningResult::StorageReadbackFailed;
    }

    return ConnectionProvisioningResult::Ready;
}

}  // namespace core
}  // namespace smart_heart
