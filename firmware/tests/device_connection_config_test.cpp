#include "smart_heart/device_connection_config.hpp"

#include <cassert>
#include <string>

using smart_heart::core::DeviceConnectionConfig;
using smart_heart::core::ConnectionStorageStatus;
using smart_heart::core::SecurityLifecycleStatus;
using smart_heart::core::ConnectionReadinessStatus;
using smart_heart::core::evaluateConnectionReadiness;

namespace {

const char* kTestCertificate =
    "-----BEGIN CERTIFICATE-----\n"
    "VEVTVA==\n"
    "-----END CERTIFICATE-----\n";

DeviceConnectionConfig validConfig() {
    DeviceConnectionConfig config;
    config.wifiSsid = "SMART-HEART-TEST";
    config.wifiPassword = "test-password";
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

    config.wifiSsid.clear();
    assert(!config.isValid());
    config = validConfig();

    config.wifiSsid = std::string(33, 's');
    assert(!config.isValid());
    config = validConfig();

    config.wifiSsid[0] = '\n';
    assert(!config.isValid());
    config = validConfig();

    config.rootCaPem = std::string(4097, 'A');
    assert(!config.isValid());
    config = validConfig();

    config.wifiPassword = "short";
    assert(!config.isValid());
    config = validConfig();

    config.wifiPassword = std::string(64, 'g');
    assert(!config.isValid());
    config = validConfig();

    config.wifiPassword = std::string(64, 'a');
    assert(config.isValid());
    config.wifiPassword = std::string(63, 'p');
    assert(config.isValid());
    config = validConfig();

    // Network readiness is fail-closed until protected storage and the
    // irreversible hardware security lifecycle are independently verified.
    assert(evaluateConnectionReadiness(config,
        ConnectionStorageStatus::NotProvisioned,
        SecurityLifecycleStatus::Verified) ==
        ConnectionReadinessStatus::StorageNotReady);
    assert(evaluateConnectionReadiness(config,
        ConnectionStorageStatus::IntegrityFailure,
        SecurityLifecycleStatus::Verified) ==
        ConnectionReadinessStatus::StorageNotReady);
    assert(evaluateConnectionReadiness(config,
        ConnectionStorageStatus::UnsupportedSchema,
        SecurityLifecycleStatus::Verified) ==
        ConnectionReadinessStatus::StorageNotReady);
    assert(evaluateConnectionReadiness(config,
        ConnectionStorageStatus::IoFailure,
        SecurityLifecycleStatus::Verified) ==
        ConnectionReadinessStatus::StorageNotReady);
    assert(evaluateConnectionReadiness(config,
        ConnectionStorageStatus::ProtectedReady,
        SecurityLifecycleStatus::NotVerified) ==
        ConnectionReadinessStatus::SecurityLifecycleNotVerified);
    assert(evaluateConnectionReadiness(config,
        ConnectionStorageStatus::ProtectedReady,
        SecurityLifecycleStatus::Unsupported) ==
        ConnectionReadinessStatus::SecurityLifecycleNotVerified);
    assert(evaluateConnectionReadiness(config,
        ConnectionStorageStatus::ProtectedReady,
        SecurityLifecycleStatus::Verified) ==
        ConnectionReadinessStatus::Ready);

    DeviceConnectionConfig invalidConfig = config;
    invalidConfig.deviceToken.clear();
    assert(evaluateConnectionReadiness(invalidConfig,
        ConnectionStorageStatus::ProtectedReady,
        SecurityLifecycleStatus::Verified) ==
        ConnectionReadinessStatus::InvalidConfiguration);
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
