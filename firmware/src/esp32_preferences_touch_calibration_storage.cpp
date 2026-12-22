#include "smart_heart/esp32_preferences_touch_calibration_storage.hpp"
#include "smart_heart/touch_calibration_record_codec.hpp"

#include <Preferences.h>

#include <cstddef>
#include <cstdint>

namespace smart_heart {
namespace platform {
namespace {

constexpr char kNamespace[] = "shtouch";
constexpr char kKey[] = "calibration";

}  // namespace

bool Esp32PreferencesTouchCalibrationStorage::load(
    ui::TouchCalibration& output) {
    Preferences preferences;
    if (!preferences.begin(kNamespace, true)) return false;
    const std::size_t length = preferences.getBytesLength(kKey);
    if (length != ui::kTouchCalibrationRecordSize) {
        preferences.end();
        return false;
    }

    std::uint8_t record[ui::kTouchCalibrationRecordSize] = {};
    const std::size_t read = preferences.getBytes(kKey, record, sizeof(record));
    preferences.end();
    if (read != sizeof(record)) return false;

    ui::TouchCalibration candidate;
    if (!ui::decodeTouchCalibrationRecord(record, sizeof(record), candidate))
        return false;
    output = candidate;
    return true;
}

bool Esp32PreferencesTouchCalibrationStorage::save(
    const ui::TouchCalibration& calibration) {
    std::uint8_t record[ui::kTouchCalibrationRecordSize] = {};
    if (!ui::encodeTouchCalibrationRecord(calibration, record, sizeof(record)))
        return false;

    Preferences preferences;
    if (!preferences.begin(kNamespace, false)) return false;
    const std::size_t written = preferences.putBytes(kKey, record, sizeof(record));
    std::uint8_t verify[ui::kTouchCalibrationRecordSize] = {};
    const std::size_t read = written == sizeof(record)
        ? preferences.getBytes(kKey, verify, sizeof(verify)) : 0;
    preferences.end();
    if (read != sizeof(record)) return false;
    for (std::size_t i = 0; i < sizeof(record); ++i) {
        if (record[i] != verify[i]) return false;
    }
    return true;
}

bool Esp32PreferencesTouchCalibrationStorage::clear() {
    Preferences preferences;
    if (!preferences.begin(kNamespace, false)) return false;
    const bool exists = preferences.isKey(kKey);
    const bool removed = !exists || preferences.remove(kKey);
    preferences.end();
    return removed;
}

}  // namespace platform
}  // namespace smart_heart
