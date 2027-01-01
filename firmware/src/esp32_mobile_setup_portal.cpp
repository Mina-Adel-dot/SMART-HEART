#include "smart_heart/esp32_mobile_setup_portal.hpp"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_random.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace smart_heart {
namespace platform {
namespace {

const IPAddress kPortalAddress(192, 168, 4, 1);
const IPAddress kPortalSubnet(255, 255, 255, 0);
const char kPasswordAlphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";

const char kPortalHtml[] = R"HTML(
<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#17131d">
<title>SMART HEART setup</title>
<style>
:root{color-scheme:dark;font-family:system-ui,-apple-system,sans-serif;background:#17131d;color:#fff}
*{box-sizing:border-box}
body{margin:0;min-height:100vh;display:grid;place-items:center;padding:22px}
main{width:min(100%,430px);padding:26px 22px;border:1px solid #514454;border-radius:22px;background:#241d2a}
.mark{font-size:13px;letter-spacing:.16em;color:#f2a6bd;font-weight:700}
h1{font-size:25px;margin:12px 0}
p{line-height:1.6;color:#e2d9e4}
.notice{margin-top:20px;padding:16px;border-radius:14px;background:#352a3b;border:1px solid #72566b}
.small{font-size:13px;color:#c8bacb}
</style>
</head>
<body>
<main>
<div class="mark">SMART HEART · A CONNECTED MEMORY</div>
<h1>Welcome</h1>
<p>Your phone is connected to the SMART HEART setup network.</p>
<div class="notice">
<strong>Secure setup is not enabled yet.</strong>
<p class="small">This device has not finished its secure-storage setup. It has not asked for your home Wi-Fi password and has not saved any network details.</p>
<p class="small" lang="ar" dir="rtl">الإعداد الآمن للجهاز لم يكتمل بعد. الجهاز لم يطلب كلمة مرور الواي فاي ولم يحفظ أي بيانات.</p>
</div>
<p class="small">Please keep this page open only while setting up the device. You can safely disconnect from this network now.</p>
</main>
</body>
</html>
)HTML";

void clearString(std::string& value) {
    if (!value.empty()) {
        volatile char* bytes = &value[0];
        for (std::size_t index = 0; index < value.size(); ++index) {
            bytes[index] = '\0';
        }
    }
    std::string empty;
    value.swap(empty);
}

bool makeSessionCredentials(std::string& ssid, std::string& passphrase) {
    // Enable the Wi-Fi subsystem before requesting entropy. Ten random bytes
    // encode an unbiased 80-bit passphrase using a 32-character alphabet.
    std::uint8_t randomBytes[12] = {};
    esp_fill_random(randomBytes, sizeof(randomBytes));

    char suffix[5] = {};
    std::snprintf(suffix, sizeof(suffix), "%02X%02X",
                  static_cast<unsigned int>(randomBytes[0]),
                  static_cast<unsigned int>(randomBytes[1]));
    ssid = "SMART-HEART-" + std::string(suffix);

    passphrase.clear();
    passphrase.reserve(16);
    for (std::size_t index = 2; index < sizeof(randomBytes); ++index) {
        const std::uint8_t value = randomBytes[index];
        passphrase.push_back(kPasswordAlphabet[(value >> 3U) & 0x1FU]);
        passphrase.push_back(kPasswordAlphabet[((value & 0x07U) << 2U) |
                                               ((index + 1 < sizeof(randomBytes))
                                                   ? (randomBytes[index + 1] >> 6U)
                                                   : 0U)]);
        if (passphrase.size() >= 16) break;
    }

    // The loop above consumes 5-bit groups from the byte stream. Keep exactly
    // 16 characters (80 bits) and reject accidental truncation.
    if (passphrase.size() != 16) {
        clearString(passphrase);
        clearString(ssid);
        return false;
    }

    volatile std::uint8_t* random = randomBytes;
    for (std::size_t index = 0; index < sizeof(randomBytes); ++index) {
        random[index] = 0;
    }
    return true;
}

}  // namespace

Esp32MobileSetupPortal::Esp32MobileSetupPortal()
    : dnsServer_(), webServer_(80), ssid_(), passphrase_(), active_(false) {}

bool Esp32MobileSetupPortal::begin() {
    if (active_) return true;

    WiFi.persistent(false);
    if (!WiFi.mode(WIFI_AP)) return false;
    delay(30);

    if (!makeSessionCredentials(ssid_, passphrase_)) {
        WiFi.mode(WIFI_OFF);
        return false;
    }

    if (!WiFi.softAPConfig(kPortalAddress, kPortalAddress, kPortalSubnet) ||
        !WiFi.softAP(ssid_.c_str(), passphrase_.c_str(), 6, false, 1)) {
        clearString(passphrase_);
        clearString(ssid_);
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_OFF);
        return false;
    }

    webServer_.on("/", HTTP_GET, [this]() { sendPortalPage(); });
    webServer_.on("/generate_204", HTTP_GET, [this]() { redirectToPortal(); });
    webServer_.on("/gen_204", HTTP_GET, [this]() { redirectToPortal(); });
    webServer_.on("/hotspot-detect.html", HTTP_GET, [this]() { redirectToPortal(); });
    webServer_.on("/connecttest.txt", HTTP_GET, [this]() { redirectToPortal(); });
    webServer_.on("/ncsi.txt", HTTP_GET, [this]() { redirectToPortal(); });
    webServer_.on("/api/status", HTTP_GET, [this]() {
        webServer_.sendHeader("Cache-Control", "no-store");
        webServer_.send(200, "application/json",
                        "{\"setupAvailable\":false,\"reason\":\"secure_storage_not_ready\"}");
    });
    webServer_.onNotFound([this]() { redirectToPortal(); });

    if (!dnsServer_.start(53, "*", kPortalAddress)) {
        clearString(passphrase_);
        clearString(ssid_);
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_OFF);
        return false;
    }

    webServer_.begin();
    active_ = true;
    return true;
}

void Esp32MobileSetupPortal::loop() {
    if (!active_) return;
    dnsServer_.processNextRequest();
    webServer_.handleClient();
}

void Esp32MobileSetupPortal::stop() {
    if (!active_) return;
    webServer_.stop();
    dnsServer_.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    clearString(passphrase_);
    clearString(ssid_);
    active_ = false;
}

bool Esp32MobileSetupPortal::isActive() const {
    return active_;
}

const std::string& Esp32MobileSetupPortal::ssid() const {
    return ssid_;
}

const std::string& Esp32MobileSetupPortal::passphrase() const {
    return passphrase_;
}

const char* Esp32MobileSetupPortal::localUrl() const {
    return "http://192.168.4.1/";
}

void Esp32MobileSetupPortal::sendPortalPage() {
    webServer_.sendHeader("Cache-Control", "no-store, max-age=0");
    webServer_.sendHeader("Pragma", "no-cache");
    webServer_.sendHeader("X-Content-Type-Options", "nosniff");
    webServer_.sendHeader("Referrer-Policy", "no-referrer");
    webServer_.sendHeader(
        "Content-Security-Policy",
        "default-src 'none'; style-src 'unsafe-inline'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'");
    webServer_.send(200, "text/html; charset=utf-8", kPortalHtml);
}

void Esp32MobileSetupPortal::redirectToPortal() {
    webServer_.sendHeader("Location", localUrl(), true);
    webServer_.sendHeader("Cache-Control", "no-store");
    webServer_.send(302, "text/plain", "");
}

}  // namespace platform
}  // namespace smart_heart
