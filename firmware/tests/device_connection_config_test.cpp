#include "smart_heart/device_connection_config.hpp"

#include <cassert>
#include <string>

using smart_heart::core::DeviceConnectionConfig;

namespace {

const char* kTestCertificate =
    "-----BEGIN CERTIFICATE-----\n"
    "VEVTVA==\n"
    "-----END CERTIFICATE-----\n";

DeviceConnectionConfig validConfig() {
    DeviceConnectionConfig config;
    config.host = "smart-heart.example.com";
    config.port = 443;
    config.deviceId = "device_01-abc";
    config.deviceToken = std::string(64, 'a');
    // Syntactically valid Base64 test fixture, not a real X.509 certificate.
    // The TLS backend remains responsible for actual certificate parsing.
    config.rootCaPem = kTestCertificate;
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

    config.rootCaPem =
        "-----BEGIN CERTIFICATE-----\n"
        "TEST-ONLY-CA-DATA\n"
        "-----END CERTIFICATE-----\n";
    assert(!config.isValid());
    config = validConfig();

    config.rootCaPem =
        "unexpected-prefix\n"
        "-----BEGIN CERTIFICATE-----\n"
        "VEVTVA==\n"
        "-----END CERTIFICATE-----\n";
    assert(!config.isValid());
    config = validConfig();

    config.rootCaPem =
        "-----BEGIN CERTIFICATE-----\n"
        "VEVTVA=A\n"
        "-----END CERTIFICATE-----\n";
    assert(!config.isValid());
    config = validConfig();

    config.rootCaPem =
        "-----BEGIN CERTIFICATE-----\n"
        "VEVTVA==\n"
        "-----END CERTIFICATE-----\n"
        "-----BEGIN CERTIFICATE-----\n"
        "Q0E=\n"
        "-----END CERTIFICATE-----\n";
    assert(config.isValid());
    config.rootCaPem += "trailing-data";
    assert(!config.isValid());
    config = validConfig();

    config.port = 80;
    assert(!config.isValid());

    return 0;
}
