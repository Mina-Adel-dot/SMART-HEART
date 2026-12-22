#include "smart_heart/connection_provisioning.hpp"

#include <cassert>
#include <string>

using namespace smart_heart::core;

namespace {

const char* kCertificate =
    "-----BEGIN CERTIFICATE-----\n"
    "VEVTVA==\n"
    "-----END CERTIFICATE-----\n";

DeviceConnectionConfig validConfig() {
    DeviceConnectionConfig config;
    config.wifiSsid = "SMART-HEART-TEST";
    config.wifiPassword = "test-password";
    config.host = "smart-heart.example.com";
    config.port = 443;
    config.deviceId = "device_01";
    config.deviceToken = std::string(64, 'b');
    config.rootCaPem = kCertificate;
    return config;
}

class FakeProtectedStore : public IProtectedDeviceConnectionStore {
public:
    FakeProtectedStore()
        : saveStatus(ConnectionStorageStatus::ProtectedReady),
          loadStatus(ConnectionStorageStatus::ProtectedReady),
          corruptReadback(false),
          saveCalls(0),
          loadCalls(0) {}

    ConnectionStorageStatus save(const DeviceConnectionConfig& config) override {
        ++saveCalls;
        if (saveStatus == ConnectionStorageStatus::ProtectedReady) {
            stored = config;
            hasValue = true;
        }
        return saveStatus;
    }

    ConnectionStorageStatus load(DeviceConnectionConfig& config) override {
        ++loadCalls;
        if (loadStatus != ConnectionStorageStatus::ProtectedReady || !hasValue) {
            return loadStatus == ConnectionStorageStatus::ProtectedReady
                ? ConnectionStorageStatus::NotProvisioned : loadStatus;
        }
        config = stored;
        if (corruptReadback) config.wifiPassword[0] = 'c';
        return loadStatus;
    }

    ConnectionStorageStatus saveStatus;
    ConnectionStorageStatus loadStatus;
    bool corruptReadback;
    int saveCalls;
    int loadCalls;
    bool hasValue = false;
    DeviceConnectionConfig stored;
};

}  // namespace

int main() {
    const DeviceConnectionConfig candidate = validConfig();
    FakeProtectedStore store;

    assert(provisionDeviceConnection(candidate,
        SecurityLifecycleStatus::NotVerified, store) ==
        ConnectionProvisioningResult::SecurityLifecycleNotVerified);
    assert(store.saveCalls == 0);
    assert(store.loadCalls == 0);

    DeviceConnectionConfig invalid = candidate;
    invalid.deviceToken.clear();
    assert(provisionDeviceConnection(invalid,
        SecurityLifecycleStatus::Verified, store) ==
        ConnectionProvisioningResult::InvalidConfiguration);
    assert(store.saveCalls == 0);

    DeviceConnectionConfig invalidWifi = candidate;
    invalidWifi.wifiPassword = "short";
    assert(provisionDeviceConnection(invalidWifi,
        SecurityLifecycleStatus::Verified, store) ==
        ConnectionProvisioningResult::InvalidConfiguration);
    assert(store.saveCalls == 0);

    store.saveStatus = ConnectionStorageStatus::IoFailure;
    assert(provisionDeviceConnection(candidate,
        SecurityLifecycleStatus::Verified, store) ==
        ConnectionProvisioningResult::StorageWriteFailed);
    assert(store.loadCalls == 0);

    store.saveStatus = ConnectionStorageStatus::ProtectedReady;
    store.loadStatus = ConnectionStorageStatus::IntegrityFailure;
    assert(provisionDeviceConnection(candidate,
        SecurityLifecycleStatus::Verified, store) ==
        ConnectionProvisioningResult::StorageReadbackFailed);

    store.loadStatus = ConnectionStorageStatus::ProtectedReady;
    store.corruptReadback = true;
    assert(provisionDeviceConnection(candidate,
        SecurityLifecycleStatus::Verified, store) ==
        ConnectionProvisioningResult::StorageReadbackMismatch);

    store.corruptReadback = false;
    assert(provisionDeviceConnection(candidate,
        SecurityLifecycleStatus::Verified, store) ==
        ConnectionProvisioningResult::Ready);
    assert(store.stored.deviceToken == candidate.deviceToken);
    return 0;
}
