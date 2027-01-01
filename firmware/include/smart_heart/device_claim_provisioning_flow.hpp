#pragma once

#include "smart_heart/connection_provisioning.hpp"
#include "smart_heart/mobile_setup_request.hpp"

#include <cstdint>
#include <string>

namespace smart_heart {
namespace core {

struct DeviceClaimRequestReceipt {
    std::string requestId;
    std::string pollToken;
    std::string comparisonPhrase;
    std::uint32_t expiresInSeconds = 0;

    bool isValid() const;
};

enum class DeviceClaimRemoteStatus {
    Pending,
    Completed,
    Rejected,
    Expired,
    Invalid
};

struct DeviceClaimPollReceipt {
    DeviceClaimRemoteStatus status = DeviceClaimRemoteStatus::Invalid;
    std::string deviceId;
    std::string deviceCredential;

    void clearSecrets();
};

// Implementations must use HTTPS with authenticated server identity and
// confidentiality. A caller must never report this flag true for setInsecure()
// or a connection that skipped peer verification.
class IAuthenticatedDeviceClaimClient {
public:
    virtual ~IAuthenticatedDeviceClaimClient() {}
    virtual bool authenticatedAndConfidential() const = 0;
    virtual bool requestClaim(
        const std::string& normalizedSetupCode,
        DeviceClaimRequestReceipt& receipt) = 0;
    virtual bool pollClaim(
        const std::string& requestId,
        const std::string& pollToken,
        DeviceClaimPollReceipt& receipt) = 0;
};

enum class DeviceClaimFlowState {
    Idle,
    AwaitingOwnerApproval,
    Ready,
    Rejected,
    Expired,
    Failed
};

enum class DeviceClaimFlowResult {
    RequestAccepted,
    Pending,
    Ready,
    InvalidInput,
    LocalChannelNotSecure,
    SecurityLifecycleNotVerified,
    ServerChannelNotSecure,
    RequestFailed,
    PollFailed,
    Rejected,
    Expired,
    InvalidServerResponse,
    StorageFailed
};

// Coordinates the phone -> device -> owner-approved cloud claim sequence.
// It deliberately contains no HTTP implementation and cannot make an
// unverified transport secure. The platform adapter must implement the
// authenticated client contract and the local portal must provide WPA2-backed
// authenticated/confidential input before calling begin().
class DeviceClaimProvisioningFlow {
public:
    DeviceClaimProvisioningFlow(
        const std::string& serverHost,
        std::uint16_t serverPort,
        const std::string& rootCaPem);

    DeviceClaimFlowResult begin(
        MobileSetupRequest& request,
        ProvisioningChannelSecurityStatus localChannel,
        SecurityLifecycleStatus lifecycle,
        IAuthenticatedDeviceClaimClient& client);

    DeviceClaimFlowResult poll(
        SecurityLifecycleStatus lifecycle,
        IAuthenticatedDeviceClaimClient& client,
        IProtectedDeviceConnectionStore& store);

    void cancel();
    DeviceClaimFlowState state() const;
    const std::string& comparisonPhrase() const;
    std::uint32_t expiresInSeconds() const;

private:
    void clearSecrets();

    std::string serverHost_;
    std::uint16_t serverPort_;
    std::string rootCaPem_;
    std::string wifiSsid_;
    std::string wifiPassword_;
    std::string requestId_;
    std::string pollToken_;
    std::string comparisonPhrase_;
    std::uint32_t expiresInSeconds_;
    DeviceClaimFlowState state_;
};

}  // namespace core
}  // namespace smart_heart
