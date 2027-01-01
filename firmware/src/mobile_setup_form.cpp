#include "smart_heart/mobile_setup_form.hpp"

namespace smart_heart {
namespace core {
namespace {

void wipe(std::string& value) {
    if (!value.empty()) {
        volatile char* bytes = &value[0];
        for (std::size_t i = 0; i < value.size(); ++i) bytes[i] = '\0';
    }
    std::string empty;
    value.swap(empty);
}

int hexValue(char value) {
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    return -1;
}

bool decodeValue(const std::string& encoded, std::string& decoded) {
    decoded.clear();
    decoded.reserve(encoded.size());
    for (std::size_t i = 0; i < encoded.size(); ++i) {
        char value = encoded[i];
        if (value == '+') {
            value = ' ';
        } else if (value == '%') {
            if (i + 2 >= encoded.size()) return false;
            const int high = hexValue(encoded[i + 1]);
            const int low = hexValue(encoded[i + 2]);
            if (high < 0 || low < 0) return false;
            value = static_cast<char>((high << 4) | low);
            i += 2;
        }
        if (value == '\0') return false;
        decoded.push_back(value);
    }
    return true;
}

}  // namespace

MobileSetupFormError decodeMobileSetupForm(
    const std::string& body,
    MobileSetupRequest& output,
    std::size_t maxBodyBytes) {
    output.clearSecrets();
    if (body.empty()) return MobileSetupFormError::MissingField;
    if (body.size() > maxBodyBytes) return MobileSetupFormError::BodyTooLarge;

    std::string ssid;
    std::string password;
    std::string setupCode;
    bool hasSsid = false;
    bool hasPassword = false;
    bool hasSetupCode = false;

    std::size_t offset = 0;
    while (offset < body.size()) {
        const std::size_t separator = body.find('&', offset);
        const std::size_t end = separator == std::string::npos ? body.size() : separator;
        if (end == offset) {
            wipe(ssid); wipe(password); wipe(setupCode);
            return MobileSetupFormError::MalformedEncoding;
        }

        const std::size_t equals = body.find('=', offset);
        if (equals == std::string::npos || equals >= end || equals == offset) {
            wipe(ssid); wipe(password); wipe(setupCode);
            return MobileSetupFormError::MalformedEncoding;
        }

        const std::string key = body.substr(offset, equals - offset);
        const std::string encodedValue = body.substr(equals + 1, end - equals - 1);
        std::string decoded;
        if (!decodeValue(encodedValue, decoded)) {
            wipe(ssid); wipe(password); wipe(setupCode); wipe(decoded);
            return MobileSetupFormError::MalformedEncoding;
        }

        bool* present = nullptr;
        std::string* destination = nullptr;
        std::size_t maxLength = 0;
        if (key == "wifiSsid") {
            present = &hasSsid; destination = &ssid; maxLength = 32;
        } else if (key == "wifiPassword") {
            present = &hasPassword; destination = &password; maxLength = 64;
        } else if (key == "setupCode") {
            present = &hasSetupCode; destination = &setupCode; maxLength = 24;
        } else {
            wipe(ssid); wipe(password); wipe(setupCode); wipe(decoded);
            return MobileSetupFormError::UnknownField;
        }

        if (*present) {
            wipe(ssid); wipe(password); wipe(setupCode); wipe(decoded);
            return MobileSetupFormError::DuplicateField;
        }
        if (decoded.size() > maxLength) {
            wipe(ssid); wipe(password); wipe(setupCode); wipe(decoded);
            return MobileSetupFormError::InvalidRequest;
        }
        *present = true;
        destination->swap(decoded);
        wipe(decoded);

        if (separator == std::string::npos) break;
        offset = separator + 1;
        if (offset == body.size()) {
            wipe(ssid); wipe(password); wipe(setupCode);
            return MobileSetupFormError::MalformedEncoding;
        }
    }

    if (!hasSsid || !hasPassword || !hasSetupCode) {
        wipe(ssid); wipe(password); wipe(setupCode);
        return MobileSetupFormError::MissingField;
    }

    MobileSetupRequest candidate;
    candidate.wifiSsid.swap(ssid);
    candidate.wifiPassword.swap(password);
    candidate.setupCode.swap(setupCode);
    if (candidate.validate() != MobileSetupValidationError::None) {
        candidate.clearSecrets();
        return MobileSetupFormError::InvalidRequest;
    }

    output.wifiSsid.swap(candidate.wifiSsid);
    output.wifiPassword.swap(candidate.wifiPassword);
    output.setupCode.swap(candidate.setupCode);
    candidate.clearSecrets();
    return MobileSetupFormError::None;
}

}  // namespace core
}  // namespace smart_heart
