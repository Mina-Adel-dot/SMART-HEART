#include "smart_heart/touch_calibration_record_codec.hpp"

#include <array>
#include <cassert>
#include <cstdint>

using namespace smart_heart::ui;

int main() {
    const TouchCalibration expected{
        120, 3820, 240, 3790, DisplayRotation::Deg270
    };
    std::array<std::uint8_t, kTouchCalibrationRecordSize> record{};
    assert(encodeTouchCalibrationRecord(expected, record.data(), record.size()));

    TouchCalibration decoded{};
    assert(decodeTouchCalibrationRecord(record.data(), record.size(), decoded));
    assert(decoded.minX == expected.minX);
    assert(decoded.maxX == expected.maxX);
    assert(decoded.minY == expected.minY);
    assert(decoded.maxY == expected.maxY);
    assert(decoded.rotation == expected.rotation);

    const TouchCalibration sentinel{
        200, 1800, 300, 1900, DisplayRotation::Deg0
    };
    decoded = sentinel;

    auto corrupted = record;
    corrupted[0] ^= 0x01;
    assert(!decodeTouchCalibrationRecord(corrupted.data(), corrupted.size(), decoded));
    assert(decoded.minX == sentinel.minX && decoded.rotation == sentinel.rotation);

    corrupted = record;
    corrupted[4] = 2;  // Unsupported record version.
    assert(!decodeTouchCalibrationRecord(corrupted.data(), corrupted.size(), decoded));

    corrupted = record;
    corrupted[10] ^= 0x80;  // CRC must reject payload corruption.
    assert(!decodeTouchCalibrationRecord(corrupted.data(), corrupted.size(), decoded));

    assert(!decodeTouchCalibrationRecord(record.data(), record.size() - 1, decoded));
    assert(!decodeTouchCalibrationRecord(record.data(), record.size() + 1, decoded));
    assert(!decodeTouchCalibrationRecord(nullptr, record.size(), decoded));

    TouchCalibration invalid = expected;
    invalid.maxX = invalid.minX + 20;
    assert(!encodeTouchCalibrationRecord(invalid, record.data(), record.size()));
    assert(!encodeTouchCalibrationRecord(expected, nullptr, record.size()));
    assert(!encodeTouchCalibrationRecord(expected, record.data(), record.size() - 1));

    return 0;
}
