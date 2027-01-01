#pragma once

#include <DNSServer.h>
#include <WebServer.h>

#include <string>

namespace smart_heart {
namespace platform {

// Temporary phone-only setup access point. This phase intentionally exposes
// no credential-submission endpoint until the protected provisioning backend
// is implemented and verified.
class Esp32MobileSetupPortal {
public:
    Esp32MobileSetupPortal();
    Esp32MobileSetupPortal(const Esp32MobileSetupPortal&) = delete;
    Esp32MobileSetupPortal& operator=(const Esp32MobileSetupPortal&) = delete;

    bool begin();
    void loop();
    void stop();

    bool isActive() const;
    const std::string& ssid() const;
    const std::string& passphrase() const;
    const char* localUrl() const;

private:
    void sendPortalPage();
    void redirectToPortal();

    DNSServer dnsServer_;
    WebServer webServer_;
    std::string ssid_;
    std::string passphrase_;
    bool active_;
};

}  // namespace platform
}  // namespace smart_heart
