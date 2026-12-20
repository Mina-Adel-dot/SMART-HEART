#include "smart_heart/device_connection_config.hpp"

namespace smart_heart {
namespace core {
namespace {

bool isAsciiAlphaNumeric(char value) {
    return (value >= 'a' && value <= 'z') ||
           (value >= 'A' && value <= 'Z') ||
           (value >= '0' && value <= '9');
}

bool isValidHost(const std::string& host) {
    if (host.empty() || host.size() > 253) return false;
    if (host.front() == '.' || host.back() == '.') return false;

    std::size_t labelLength = 0;
    bool previousWasHyphen = false;
    for (std::size_t i = 0; i < host.size(); ++i) {
        const char value = host[i];
        if (value == '.') {
            if (labelLength == 0 || previousWasHyphen) return false;
            labelLength = 0;
            previousWasHyphen = false;
            continue;
        }
        if (value == '-') {
            if (labelLength == 0) return false;
            previousWasHyphen = true;
        } else {
            if (!isAsciiAlphaNumeric(value)) return false;
            previousWasHyphen = false;
        }
        ++labelLength;
        if (labelLength > 63) return false;
    }
    return labelLength > 0 && !previousWasHyphen;
}

bool isValidDeviceId(const std::string& value) {
    if (value.empty() || value.size() > 64) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const char c = value[i];
        if (!isAsciiAlphaNumeric(c) && c != '_' && c != '-') return false;
    }
    return true;
}

bool isHexToken(const std::string& value) {
    // Cloud Worker issues 32 random bytes encoded as 64 lowercase hex chars.
    if (value.size() != 64) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const char c = value[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

bool hasCaCertificate(const std::string& pem) {
    return pem.find("-----BEGIN CERTIFICATE-----") != std::string::npos &&
           pem.find("-----END CERTIFICATE-----") != std::string::npos;
}

}  // namespace

bool DeviceConnectionConfig::isValid() const {
    return isValidHost(host) && port == 443 &&
           isValidDeviceId(deviceId) && isHexToken(deviceToken) &&
           hasCaCertificate(rootCaPem);
}

std::string DeviceConnectionConfig::websocketPath() const {
    if (!isValidDeviceId(deviceId)) return std::string();
    return "/ws/device/devices/" + deviceId;
}

}  // namespace core
}  // namespace smart_heart
