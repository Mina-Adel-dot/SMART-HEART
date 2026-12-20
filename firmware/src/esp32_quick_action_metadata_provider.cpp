#include "smart_heart/esp32_quick_action_metadata_provider.hpp"

#include <Preferences.h>
#include <esp_random.h>

#include <cstdio>
#include <ctime>
#include <string>

namespace smart_heart {
namespace platform {
namespace {

const char* kIdentityNamespace = "sh_identity";
const char* kDeviceIdKey = "device_id";
const std::time_t kMinimumTrustedEpoch = 1767225600;  // 2026-01-01T00:00:00Z

bool makeUuid(std::string& output) {
    std::uint8_t bytes[16] = {};
    esp_fill_random(bytes, sizeof(bytes));

    // RFC 4122 version 4 UUID and variant bits.
    bytes[6] = static_cast<std::uint8_t>((bytes[6] & 0x0F) | 0x40);
    bytes[8] = static_cast<std::uint8_t>((bytes[8] & 0x3F) | 0x80);

    char value[37] = {};
    const int written = std::snprintf(
        value, sizeof(value),
        "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        bytes[0], bytes[1], bytes[2], bytes[3],
        bytes[4], bytes[5], bytes[6], bytes[7],
        bytes[8], bytes[9], bytes[10], bytes[11],
        bytes[12], bytes[13], bytes[14], bytes[15]);
    if (written != 36) return false;
    output.assign(value, 36);
    return true;
}

bool makeUtcTimestamp(std::string& output) {
    const std::time_t now = std::time(nullptr);
    if (now < kMinimumTrustedEpoch) return false;

    std::tm utc = {};
    if (gmtime_r(&now, &utc) == nullptr) return false;

    char value[21] = {};
    const int written = std::snprintf(
        value, sizeof(value), "%04d-%02d-%02dT%02d:%02d:%02dZ",
        utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
        utc.tm_hour, utc.tm_min, utc.tm_sec);
    if (written != 20) return false;
    output.assign(value, 20);
    return true;
}

}  // namespace

bool Esp32QuickActionMetadataProvider::create(
    const std::string& quickActionId,
    core::QuickActionEvent& event) const {
    Preferences preferences;
    if (!preferences.begin(kIdentityNamespace, true)) return false;
    const std::string deviceId = preferences.getString(kDeviceIdKey, "").c_str();
    preferences.end();

    if (deviceId.empty()) return false;

    core::QuickActionEvent candidate;
    candidate.deviceId = deviceId;
    candidate.quickActionId = quickActionId;
    if (!makeUuid(candidate.eventId) || !makeUtcTimestamp(candidate.createdAt) ||
        !core::isValidQuickActionEvent(candidate)) {
        return false;
    }

    event = candidate;
    return true;
}

}  // namespace platform
}  // namespace smart_heart
