#pragma once

#include <cstdint>
#include <string>

namespace smart_heart {
namespace core {

// Runtime-only connection material. The device credential must be provisioned
// out of band; never place it in source control or diagnostic output.
struct DeviceConnectionConfig {
    std::string host;
    std::uint16_t port = 443;
    std::string deviceId;
    std::string deviceToken;
    std::string rootCaPem;

    bool isValid() const;
    std::string websocketPath() const;
};

// These states are supplied by a future protected-store / hardware lifecycle
// adapter. Ordinary Preferences storage must never report AuthenticatedReady.
enum class ConnectionStorageStatus {
    AuthenticatedReady,
    NotProvisioned,
    IntegrityFailure,
    UnsupportedSchema,
    IoFailure
};

enum class SecurityLifecycleStatus {
    Verified,
    NotVerified,
    Unsupported
};

enum class ConnectionReadinessStatus {
    Ready,
    StorageNotReady,
    SecurityLifecycleNotVerified,
    InvalidConfiguration
};

// Pure fail-closed policy. This function does not initialize Wi-Fi or TLS.
ConnectionReadinessStatus evaluateConnectionReadiness(
    const DeviceConnectionConfig& config,
    ConnectionStorageStatus storageStatus,
    SecurityLifecycleStatus lifecycleStatus);
};

}  // namespace core
}  // namespace smart_heart
