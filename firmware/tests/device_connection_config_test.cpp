#include "smart_heart/device_connection_config.hpp"

#include <cassert>
#include <string>

using smart_heart::core::DeviceConnectionConfig;

namespace {

DeviceConnectionConfig validConfig() {
    DeviceConnectionConfig config;
    config.host = "smart-heart.example.com";
    config.port = 443;
    config.deviceId = "device_01-abc";
    config.deviceToken = std::string(64, 'a');
    config.rootCaPem =
        "-----BEGIN CERTIFICATE-----\n"
        "TEST-ONLY-CA-DATA\n"
        "-----END CERTIFICATE-----\n";
    return config;
}

}  // namespace

int main() {
    DeviceConnectionConfig config = validConfig();
    assert(config.isValid());
    assert(config.websocketPath() == "/ws/device/devices/device_01-abc");

    config.host = "https://smart-heart.example.com";
    assert(!config.isValid());
    config = validConfig();

    config.deviceId = "../owner";
    assert(!config.isValid());
    config = validConfig();

    config.deviceToken = std::string(63, 'a');
    assert(!config.isValid());
    config = validConfig();

    config.deviceToken[4] = 'G';
    assert(!config.isValid());
    config = validConfig();

    config.rootCaPem.clear();
    assert(!config.isValid());
    config = validConfig();

    config.port = 80;
    assert(!config.isValid());

    return 0;
}
