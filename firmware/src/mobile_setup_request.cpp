#include "smart_heart/mobile_setup_request.hpp"

#include <cstddef>

namespace smart_heart {
namespace core {
namespace {

bool isHex(char value) {
    return (value >= '0' && value <= '9') ||
        (value >= 'a' && value <= 'f') ||
        (value >= 'A' && value <= 'F');
}

char toUpperHex(char value) {
    return value >= 'a' && value <= 'f'
        ? static_cast<char>(value - ('a' - 'A'))
        : value;
}

void wipeString(std::string& value) {
    if (!value.empty()) {
        volatile char* bytes = &value[0];
        for (std::size_t index = 0; index < value.size(); ++index) {
            bytes[index] = '\0';
        }
    }
    std::string empty;
    value.swap(empty);
}

bool validWifiPassword(const std::string& password) {
    if (password.size() == 64) {
        for (std::size_t index = 0; index < password.size(); ++index) {
            if (!isHex(password[index])) return false;
        }
        return true;
    }

    if (password.size() < 8 || password.size() > 63) return false;
    for (std::size_t index = 0; index < password.size(); ++index) {
        const unsigned char value = static_cast<unsigned char>(password[index]);
        if (value < 0x20U || value > 0x7EU) return false;
    }
    return true;
}

}  // namespace

bool MobileSetupRequest::normalizedSetupCode(std::string& normalized) const {
    normalized.clear();
    std::size_t begin = 0;
    std::size_t end = setupCode.size();
    while (begin < end && (setupCode[begin] == ' ' || setupCode[begin] == '\t' ||
                           setupCode[begin] == '\r' || setupCode[begin] == '\n')) {
        ++begin;
    }
    while (end > begin && (setupCode[end - 1] == ' ' || setupCode[end - 1] == '\t' ||
                           setupCode[end - 1] == '\r' || setupCode[end - 1] == '\n')) {
        --end;
    }

    if (end - begin > 24) return false;
    normalized.reserve(20);
    for (std::size_t index = begin; index < end; ++index) {
        const char value = setupCode[index];
        if (value == '-') continue;
        if (!isHex(value) || normalized.size() >= 20) {
            normalized.clear();
            return false;
        }
        normalized.push_back(toUpperHex(value));
    }
    if (normalized.size() != 20) {
        normalized.clear();
        return false;
    }
    return true;
}

MobileSetupValidationError MobileSetupRequest::validate() const {
    if (wifiSsid.empty() || wifiSsid.size() > 32) {
        return MobileSetupValidationError::InvalidWifiSsid;
    }
    for (std::size_t index = 0; index < wifiSsid.size(); ++index) {
        const unsigned char value = static_cast<unsigned char>(wifiSsid[index]);
        if (value < 0x20U || value == 0x7FU) {
            return MobileSetupValidationError::InvalidWifiSsid;
        }
    }
    if (!validWifiPassword(wifiPassword)) {
        return MobileSetupValidationError::InvalidWifiPassword;
    }
    std::string normalized;
    if (!normalizedSetupCode(normalized)) {
        return MobileSetupValidationError::InvalidSetupCode;
    }
    wipeString(normalized);
    return MobileSetupValidationError::None;
}

void MobileSetupRequest::clearSecrets() {
    wipeString(wifiPassword);
    wipeString(setupCode);
    wipeString(wifiSsid);
}

}  // namespace core
}  // namespace smart_heart
