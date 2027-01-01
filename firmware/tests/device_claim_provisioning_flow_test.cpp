#include "smart_heart/device_claim_provisioning_flow.hpp"

#include <cassert>
#include <string>

using namespace smart_heart::core;

namespace {
const char* kCa =
    "-----BEGIN CERTIFICATE-----\n"
    "VEVTVA==\n"
    "-----END CERTIFICATE-----\n";

MobileSetupRequest validRequest() {
    MobileSetupRequest request;
    request.wifiSsid = "Home WiFi";
    request.wifiPassword = "correct-horse-battery";
    request.setupCode = "a1b2-c3d4-e5f6-7890-abcd";
    return request;
}

class FakeClient : public IAuthenticatedDeviceClaimClient {
public:
    bool secure = true;
    bool requestOk = true;
    bool pollOk = true;
    DeviceClaimRemoteStatus remoteStatus = DeviceClaimRemoteStatus::Pending;
    std::string lastSetupCode;
    std::string lastRequestId;
    std::string lastPollToken;

    bool authenticatedAndConfidential() const override { return secure; }
    bool requestClaim(const std::string& code, DeviceClaimRequestReceipt& receipt) override {
        lastSetupCode = code;
        if (!requestOk) return false;
        receipt.requestId = "12345678-1234-4234-8234-123456789abc";
        receipt.pollToken = std::string(64, 'a');
        receipt.comparisonPhrase = "amber-river";
        receipt.expiresInSeconds = 600;
        return true;
    }
    bool pollClaim(const std::string& id, const std::string& token,
                   DeviceClaimPollReceipt& receipt) override {
        lastRequestId = id;
        lastPollToken = token;
        if (!pollOk) return false;
        receipt.status = remoteStatus;
        if (remoteStatus == DeviceClaimRemoteStatus::Completed) {
            receipt.deviceId = "device_01";
            receipt.deviceCredential = std::string(64, 'b');
        }
        return true;
    }
};

class FakeStore : public IProtectedDeviceConnectionStore {
public:
    ConnectionStorageStatus saveStatus = ConnectionStorageStatus::ProtectedReady;
    ConnectionStorageStatus loadStatus = ConnectionStorageStatus::ProtectedReady;
    DeviceConnectionConfig saved;
    int saves = 0;
    int loads = 0;

    ConnectionStorageStatus save(const DeviceConnectionConfig& config) override {
        ++saves;
        if (saveStatus == ConnectionStorageStatus::ProtectedReady) saved = config;
        return saveStatus;
    }
    ConnectionStorageStatus load(DeviceConnectionConfig& config) override {
        ++loads;
        if (loadStatus != ConnectionStorageStatus::ProtectedReady) return loadStatus;
        config = saved;
        return loadStatus;
    }
};

void testRejectsUntrustedChannelsBeforeRequest() {
    DeviceClaimProvisioningFlow flow("smart-heart-api.smartheart.workers.dev", 443, kCa);
    FakeClient client;
    MobileSetupRequest request = validRequest();
    assert(flow.begin(request, ProvisioningChannelSecurityStatus::Untrusted,
        SecurityLifecycleStatus::Verified, client) == DeviceClaimFlowResult::LocalChannelNotSecure);
    assert(client.lastSetupCode.empty());
    assert(request.wifiPassword.empty());
}

void testWaitsForApprovalAndPersistsOnlyAfterCompletion() {
    DeviceClaimProvisioningFlow flow("smart-heart-api.smartheart.workers.dev", 443, kCa);
    FakeClient client;
    FakeStore store;
    MobileSetupRequest request = validRequest();

    assert(flow.begin(request, ProvisioningChannelSecurityStatus::AuthenticatedAndConfidential,
        SecurityLifecycleStatus::Verified, client) == DeviceClaimFlowResult::RequestAccepted);
    assert(flow.state() == DeviceClaimFlowState::AwaitingOwnerApproval);
    assert(flow.comparisonPhrase() == "amber-river");
    assert(client.lastSetupCode == "A1B2C3D4E5F67890ABCD");
    assert(request.setupCode.empty());
    assert(store.saves == 0);

    assert(flow.poll(SecurityLifecycleStatus::Verified, client, store) == DeviceClaimFlowResult::Pending);
    assert(store.saves == 0);

    client.remoteStatus = DeviceClaimRemoteStatus::Completed;
    assert(flow.poll(SecurityLifecycleStatus::Verified, client, store) == DeviceClaimFlowResult::Ready);
    assert(flow.state() == DeviceClaimFlowState::Ready);
    assert(store.saves == 1);
    assert(store.loads == 1);
    assert(store.saved.wifiSsid == "Home WiFi");
    assert(store.saved.deviceId == "device_01");
    assert(store.saved.deviceToken == std::string(64, 'b'));
    assert(flow.comparisonPhrase().empty());
}

void testRejectsInsecureServerAndUnverifiedLifecycle() {
    DeviceClaimProvisioningFlow flow("smart-heart-api.smartheart.workers.dev", 443, kCa);
    FakeClient client;
    MobileSetupRequest request = validRequest();
    client.secure = false;
    assert(flow.begin(request, ProvisioningChannelSecurityStatus::AuthenticatedAndConfidential,
        SecurityLifecycleStatus::Verified, client) == DeviceClaimFlowResult::ServerChannelNotSecure);
    assert(client.lastSetupCode.empty());

    client.secure = true;
    request = validRequest();
    assert(flow.begin(request, ProvisioningChannelSecurityStatus::AuthenticatedAndConfidential,
        SecurityLifecycleStatus::NotVerified, client) == DeviceClaimFlowResult::SecurityLifecycleNotVerified);
    assert(client.lastSetupCode.empty());
}

void testRejectedAndExpiredClaimsClearState() {
    for (int i = 0; i < 2; ++i) {
        DeviceClaimProvisioningFlow flow("smart-heart-api.smartheart.workers.dev", 443, kCa);
        FakeClient client;
        FakeStore store;
        MobileSetupRequest request = validRequest();
        assert(flow.begin(request, ProvisioningChannelSecurityStatus::AuthenticatedAndConfidential,
            SecurityLifecycleStatus::Verified, client) == DeviceClaimFlowResult::RequestAccepted);
        client.remoteStatus = i == 0 ? DeviceClaimRemoteStatus::Rejected : DeviceClaimRemoteStatus::Expired;
        const DeviceClaimFlowResult expected = i == 0 ? DeviceClaimFlowResult::Rejected : DeviceClaimFlowResult::Expired;
        assert(flow.poll(SecurityLifecycleStatus::Verified, client, store) == expected);
        assert(store.saves == 0);
        assert(flow.comparisonPhrase().empty());
    }
}

void testStorageFailureFailsClosed() {
    DeviceClaimProvisioningFlow flow("smart-heart-api.smartheart.workers.dev", 443, kCa);
    FakeClient client;
    FakeStore store;
    store.saveStatus = ConnectionStorageStatus::IoFailure;
    MobileSetupRequest request = validRequest();
    assert(flow.begin(request, ProvisioningChannelSecurityStatus::AuthenticatedAndConfidential,
        SecurityLifecycleStatus::Verified, client) == DeviceClaimFlowResult::RequestAccepted);
    client.remoteStatus = DeviceClaimRemoteStatus::Completed;
    assert(flow.poll(SecurityLifecycleStatus::Verified, client, store) == DeviceClaimFlowResult::StorageFailed);
    assert(flow.state() == DeviceClaimFlowState::Failed);
}

}  // namespace

int main() {
    testRejectsUntrustedChannelsBeforeRequest();
    testWaitsForApprovalAndPersistsOnlyAfterCompletion();
    testRejectsInsecureServerAndUnverifiedLifecycle();
    testRejectedAndExpiredClaimsClearState();
    testStorageFailureFailsClosed();
    return 0;
}
