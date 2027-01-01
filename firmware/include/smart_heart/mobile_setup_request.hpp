#pragma once

#include <string>

namespace smart_heart {
namespace core {

enum class MobileSetupValidationError {
    None,
    InvalidWifiSsid,
    InvalidWifiPassword,
    InvalidSetupCode
};

// Volatile-only material received from the phone setup page. This value must
// never be serialized to Preferences, LittleFS, SD, logs, or source control.
struct MobileSetupRequest {
    std::string wifiSsid;
    std::string wifiPassword;
    std::string setupCode;

    MobileSetupValidationError validate() const;
    bool normalizedSetupCode(std::string& normalized) const;
    void clearSecrets();
};

}  // namespace core
}  // namespace smart_heart
