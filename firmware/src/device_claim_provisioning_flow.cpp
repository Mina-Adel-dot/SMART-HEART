#include "smart_heart/device_claim_provisioning_flow.hpp"

#include <cstddef>

namespace smart_heart {
namespace core {
namespace {

void wipe(std::string& value) {
    if (!value.empty()) {
        volatile char* bytes = &value[0];
        for (std::size_t i = 0; i < value.size(); ++i) bytes[i] = '\\0';
    }
    std::string empty;
    value.swap(empty);
}

bool isHexString(const std::string& value, std::size_t expectedLength) {
    if (value.size() != expectedLength) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const char c = value[i];
        if (!((c >= '0' && c <= '9') ||
              (c >= 'a' && c <= 'f') ||
              (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

bool isUuid(const std::string& value) {
    if (value.size() != 36) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (value[i] != '-') return false;
        } else if (!((value[i] >= '0' && value[i] <= '9') ||
                     (value[i] >= 'a' && value[i] <= 'f') ||
                     (value[i] >= 'A' && value[i] <= 'F'))) {
            return false;
        }
    }
    return true;
}

}  // namespace

bool DeviceClaimRequestReceipt::isValid() const {
    return isUuid(requestId) && isHexString(pollToken, 64) &&
        comparisonPhrase.size() >= 3 && comparisonPhrase.size() <= 40 &&
        expiresInSeconds > 0 && expiresInSeconds <= 600;
}

void DeviceClaimPollReceipt::clearSecrets() {
    wipe(deviceCredential);
    wipe(deviceId);
}

DeviceClaimProvisioningFlow::DeviceClaimProvisioningFlow(
    const std::string& serverHost,
    std::uint16_t serverPort,
    const std::string& rootCaPem)
    : serverHost_(serverHost),
      serverPort_(serverPort),
      rootCaPem_(rootCaPem),
      expiresInSeconds_(0),
      state_(DeviceClaimFlowState::Idle) {}

DeviceClaimFlowResult DeviceClaimProvisioningFlow::begin(
    MobileSetupRequest& request,
    ProvisioningChannelSecurityStatus localChannel,
    SecurityLifecycleStatus lifecycle,
    IAuthenticatedDeviceClaimClient& client) {
    if (state_ == DeviceClaimFlowState::AwaitingOwnerApproval ||
        state_ == DeviceClaimFlowState::Ready) {
        return DeviceClaimFlowResult::InvalidInput;
    }
    clearSecrets();
    state_ = DeviceClaimFlowState::Idle;

    if (localChannel != ProvisioningChannelSecurityStatus::AuthenticatedAndConfidential) {
        request.clearSecrets();
        return DeviceClaimFlowResult::LocalChannelNotSecure;
    }
    if (lifecycle != SecurityLifecycleStatus::Verified) {
        request.clearSecrets();
        return DeviceClaimFlowResult::SecurityLifecycleNotVerified;
    }
    if (!client.authenticatedAndConfidential()) {
        request.clearSecrets();
        return DeviceClaimFlowResult::ServerChannelNotSecure;
    }
    if (request.validate() != MobileSetupValidationError::None ||
        serverHost_.empty() || serverPort_ != 443 || rootCaPem_.empty()) {
        request.clearSecrets();
        return DeviceClaimFlowResult::InvalidInput;
    }

    std::string normalizedCode;
    if (!request.normalizedSetupCode(normalizedCode)) {
        request.clearSecrets();
        return DeviceClaimFlowResult::InvalidInput;
    }

    DeviceClaimRequestReceipt receipt;
    const bool requested = client.requestClaim(normalizedCode, receipt);
    wipe(normalizedCode);
    wipe(request.setupCode);
    if (!requested) {
        request.clearSecrets();
        receipt.requestId.clear();
        wipe(receipt.pollToken);
        wipe(receipt.comparisonPhrase);
        state_ = DeviceClaimFlowState::Failed;
        return DeviceClaimFlowResult::RequestFailed;
    }
    if (!receipt.isValid()) {
        request.clearSecrets();
        wipe(receipt.pollToken);
        wipe(receipt.comparisonPhrase);
        state_ = DeviceClaimFlowState::Failed;
        return DeviceClaimFlowResult::InvalidServerResponse;
    }

    wifiSsid_.swap(request.wifiSsid);
    wifiPassword_.swap(request.wifiPassword);
    request.clearSecrets();
    requestId_.swap(receipt.requestId);
    pollToken_.swap(receipt.pollToken);
    comparisonPhrase_.swap(receipt.comparisonPhrase);
    expiresInSeconds_ = receipt.expiresInSeconds;
    state_ = DeviceClaimFlowState::AwaitingOwnerApproval;
    return DeviceClaimFlowResult::RequestAccepted;
}

DeviceClaimFlowResult DeviceClaimProvisioningFlow::poll(
    SecurityLifecycleStatus lifecycle,
    IAuthenticatedDeviceClaimClient& client,
    IProtectedDeviceConnectionStore& store) {
    if (state_ != DeviceClaimFlowState::AwaitingOwnerApproval) {
        return DeviceClaimFlowResult::InvalidInput;
    }
    if (lifecycle != SecurityLifecycleStatus::Verified) {
        clearSecrets();
        state_ = DeviceClaimFlowState::Failed;
        return DeviceClaimFlowResult::SecurityLifecycleNotVerified;
    }
    if (!client.authenticatedAndConfidential()) {
        return DeviceClaimFlowResult::ServerChannelNotSecure;
    }

    DeviceClaimPollReceipt receipt;
    if (!client.pollClaim(requestId_, pollToken_, receipt)) {
        receipt.clearSecrets();
        return DeviceClaimFlowResult::PollFailed;
    }

    if (receipt.status == DeviceClaimRemoteStatus::Pending) {
        receipt.clearSecrets();
        return DeviceClaimFlowResult::Pending;
    }
    if (receipt.status == DeviceClaimRemoteStatus::Rejected) {
        receipt.clearSecrets();
        clearSecrets();
        state_ = DeviceClaimFlowState::Rejected;
        return DeviceClaimFlowResult::Rejected;
    }
    if (receipt.status == DeviceClaimRemoteStatus::Expired) {
        receipt.clearSecrets();
        clearSecrets();
        state_ = DeviceClaimFlowState::Expired;
        return DeviceClaimFlowResult::Expired;
    }
    if (receipt.status != DeviceClaimRemoteStatus::Completed ||
        receipt.deviceId.empty() || receipt.deviceId.size() > 64 ||
        !isHexString(receipt.deviceCredential, 64)) {
        receipt.clearSecrets();
        clearSecrets();
        state_ = DeviceClaimFlowState::Failed;
        return DeviceClaimFlowResult::InvalidServerResponse;
    }

    DeviceConnectionConfig candidate;
    candidate.wifiSsid = wifiSsid_;
    candidate.wifiPassword = wifiPassword_;
    candidate.host = serverHost_;
    candidate.port = serverPort_;
    candidate.deviceId = receipt.deviceId;
    candidate.deviceToken = receipt.deviceCredential;
    candidate.rootCaPem = rootCaPem_;

    const ConnectionProvisioningResult saved = provisionDeviceConnection(
        candidate,
        lifecycle,
        ProvisioningChannelSecurityStatus::AuthenticatedAndConfidential,
        store);

    wipe(candidate.wifiPassword);
    wipe(candidate.deviceToken);
    wipe(candidate.wifiSsid);
    wipe(candidate.deviceId);
    wipe(candidate.rootCaPem);
    receipt.clearSecrets();
    clearSecrets();

    if (saved != ConnectionProvisioningResult::Ready) {
        state_ = DeviceClaimFlowState::Failed;
        return DeviceClaimFlowResult::StorageFailed;
    }

    state_ = DeviceClaimFlowState::Ready;
    return DeviceClaimFlowResult::Ready;
}

void DeviceClaimProvisioningFlow::clearSecrets() {
    wipe(wifiSsid_);
    wipe(wifiPassword_);
    wipe(requestId_);
    wipe(pollToken_);
    wipe(comparisonPhrase_);
    expiresInSeconds_ = 0;
}

void DeviceClaimProvisioningFlow::cancel() {
    clearSecrets();
    state_ = DeviceClaimFlowState::Idle;
}

DeviceClaimFlowState DeviceClaimProvisioningFlow::state() const {
    return state_;
}

const std::string& DeviceClaimProvisioningFlow::comparisonPhrase() const {
    return comparisonPhrase_;
}

std::uint32_t DeviceClaimProvisioningFlow::expiresInSeconds() const {
    return expiresInSeconds_;
}

}  // namespace core
}  // namespace smart_heart
