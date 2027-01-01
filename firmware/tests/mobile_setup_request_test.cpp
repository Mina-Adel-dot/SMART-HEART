#include "smart_heart/mobile_setup_request.hpp"

#include <cassert>
#include <string>

using smart_heart::core::MobileSetupRequest;
using smart_heart::core::MobileSetupValidationError;

int main() {
    MobileSetupRequest request;
    request.wifiSsid = "Home WiFi";
    request.wifiPassword = "correct-horse-battery";
    request.setupCode = "a1b2-c3d4-e5f6-7890-abcd";
    assert(request.validate() == MobileSetupValidationError::None);

    std::string normalized;
    assert(request.normalizedSetupCode(normalized));
    assert(normalized == "A1B2C3D4E5F67890ABCD");

    request.wifiSsid.clear();
    assert(request.validate() == MobileSetupValidationError::InvalidWifiSsid);
    request.wifiSsid = "Home WiFi";
    request.wifiPassword = "short";
    assert(request.validate() == MobileSetupValidationError::InvalidWifiPassword);

    request.wifiPassword = std::string(64, 'a');
    assert(request.validate() == MobileSetupValidationError::None);
    request.wifiPassword[12] = 'g';
    assert(request.validate() == MobileSetupValidationError::InvalidWifiPassword);

    request.wifiPassword = "correct-horse-battery";
    request.wifiSsid = std::string(33, 'x');
    assert(request.validate() == MobileSetupValidationError::InvalidWifiSsid);
    request.wifiSsid = "Home\nWiFi";
    assert(request.validate() == MobileSetupValidationError::InvalidWifiSsid);

    request.wifiSsid = "Home WiFi";
    request.setupCode = "ABC";
    assert(request.validate() == MobileSetupValidationError::InvalidSetupCode);
    request.setupCode = "0000-0000-0000-0000-000G";
    assert(request.validate() == MobileSetupValidationError::InvalidSetupCode);
    request.setupCode = "000000000000000000000";
    assert(request.validate() == MobileSetupValidationError::InvalidSetupCode);

    request.wifiPassword = "correct-horse-battery";
    request.setupCode = "ABCD-EF01-2345-6789-ABCD";
    request.clearSecrets();
    assert(request.wifiSsid.empty());
    assert(request.wifiPassword.empty());
    assert(request.setupCode.empty());

    return 0;
}
