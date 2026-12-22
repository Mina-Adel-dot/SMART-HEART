#include "smart_heart/device_connection_config.hpp"

namespace smart_heart {
namespace core {
namespace {

const char* kCertificateBegin = "-----BEGIN CERTIFICATE-----";
const char* kCertificateEnd = "-----END CERTIFICATE-----";

bool isAsciiAlphaNumeric(char value) {
    return (value >= 'a' && value <= 'z') ||
           (value >= 'A' && value <= 'Z') ||
           (value >= '0' && value <= '9');
}

bool isWhitespace(char value) {
    return value == ' ' || value == '\t' || value == '\r' || value == '\n';
}

bool isBase64Character(char value) {
    return (value >= 'A' && value <= 'Z') ||
           (value >= 'a' && value <= 'z') ||
           (value >= '0' && value <= '9') ||
           value == '+' || value == '/';
}

bool isValidBase64Block(const std::string& value) {
    std::string compact;
    compact.reserve(value.size());
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (!isWhitespace(value[i])) compact.push_back(value[i]);
    }

    if (compact.empty() || compact.size() % 4 != 0) return false;

    std::size_t padding = 0;
    if (compact.back() == '=') {
        padding = 1;
        if (compact.size() >= 2 && compact[compact.size() - 2] == '=') {
            padding = 2;
        }
    }
    if (padding > 2 || compact.size() <= padding) return false;

    const std::size_t dataLength = compact.size() - padding;
    for (std::size_t i = 0; i < dataLength; ++i) {
        if (!isBase64Character(compact[i])) return false;
    }
    for (std::size_t i = dataLength; i < compact.size(); ++i) {
        if (compact[i] != '=') return false;
    }
    return true;
}

bool hasCaCertificate(const std::string& pem) {
    std::size_t cursor = 0;
    std::size_t certificateCount = 0;
    const std::string beginMarker(kCertificateBegin);
    const std::string endMarker(kCertificateEnd);

    while (cursor < pem.size()) {
        while (cursor < pem.size() && isWhitespace(pem[cursor])) ++cursor;
        if (cursor == pem.size()) break;

        if (pem.compare(cursor, beginMarker.size(), beginMarker) != 0) {
            return false;
        }
        cursor += beginMarker.size();

        const std::size_t end = pem.find(endMarker, cursor);
        if (end == std::string::npos ||
            !isValidBase64Block(pem.substr(cursor, end - cursor))) {
            return false;
        }

        cursor = end + endMarker.size();
        ++certificateCount;
    }

    // This validates PEM envelope/base64 structure only. The TLS backend must
    // still parse the X.509 certificate and verify the peer during handshake.
    return certificateCount > 0;
}


bool isValidWifiSsid(const std::string& ssid) {
    if (ssid.empty() || ssid.size() > 32) return false;
    for (std::size_t i = 0; i < ssid.size(); ++i) {
        const unsigned char value = static_cast<unsigned char>(ssid[i]);
        if (value < 0x20U || value == 0x7FU) return false;
    }
    return true;
}

bool isValidWifiPassword(const std::string& password) {
    if (password.size() == 64) {
        for (std::size_t i = 0; i < password.size(); ++i) {
            const char value = password[i];
            const bool hex = (value >= '0' && value <= '9') ||
                (value >= 'a' && value <= 'f') ||
                (value >= 'A' && value <= 'F');
            if (!hex) return false;
        }
        return true;
    }

    if (password.size() < 8 || password.size() > 63) return false;
    for (std::size_t i = 0; i < password.size(); ++i) {
        const unsigned char value = static_cast<unsigned char>(password[i]);
        if (value < 0x20U || value > 0x7EU) return false;
    }
    return true;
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

}  // namespace

bool DeviceConnectionConfig::isValid() const {
    return isValidWifiSsid(wifiSsid) && isValidWifiPassword(wifiPassword) &&
           rootCaPem.size() <= 4096 && isValidHost(host) && port == 443 &&
           isValidDeviceId(deviceId) && isHexToken(deviceToken) &&
           hasCaCertificate(rootCaPem);
}

std::string DeviceConnectionConfig::websocketPath() const {
    if (!isValidDeviceId(deviceId)) return std::string();
    return "/ws/device/devices/" + deviceId;
}

ConnectionReadinessStatus evaluateConnectionReadiness(
    const DeviceConnectionConfig& config,
    ConnectionStorageStatus storageStatus,
    SecurityLifecycleStatus lifecycleStatus) {
    if (storageStatus != ConnectionStorageStatus::ProtectedReady) {
        return ConnectionReadinessStatus::StorageNotReady;
    }
    if (lifecycleStatus != SecurityLifecycleStatus::Verified) {
        return ConnectionReadinessStatus::SecurityLifecycleNotVerified;
    }
    if (!config.isValid()) {
        return ConnectionReadinessStatus::InvalidConfiguration;
    }
    return ConnectionReadinessStatus::Ready;
}

}  // namespace core
}  // namespace smart_heart
