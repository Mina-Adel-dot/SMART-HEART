#include "smart_heart/esp32_websocket_transport.hpp"

#include <string>

namespace smart_heart {
namespace platform {
namespace {

const std::size_t kMaximumWebSocketFrameBytes = 8192;
const unsigned long kReconnectIntervalMs = 5000;

}  // namespace

Esp32WebSocketTransport::Esp32WebSocketTransport()
    : configured_(false) {}

bool Esp32WebSocketTransport::begin(const core::DeviceConnectionConfig& config) {
    // Always retire any previous session before validating/replacing credentials.
    // This prevents an old authenticated socket surviving a failed reconfiguration.
    client_.disconnect();
    configured_ = false;
    if (!config.isValid()) {
        return false;
    }

    config_ = config;
    const std::string path = config_.websocketPath();
    const std::string authorization =
        "Authorization: Bearer " + config_.deviceToken + "\r\n";

    // beginSslWithCA configures certificate-chain verification on ESP32.
    // No insecure TLS fallback is permitted.
    client_.beginSslWithCA(
        config_.host.c_str(),
        config_.port,
        path.c_str(),
        config_.rootCaPem.c_str());

    client_.setExtraHeaders(authorization.c_str());
    client_.setReconnectInterval(kReconnectIntervalMs);
    client_.enableHeartbeat(25000, 10000, 2);
    configured_ = true;
    return true;
}

void Esp32WebSocketTransport::loop() {
    if (configured_) client_.loop();
}

bool Esp32WebSocketTransport::isConnected() {
    return configured_ && client_.isConnected();
}

void Esp32WebSocketTransport::disconnect() {
    configured_ = false;
    client_.disconnect();
}

void Esp32WebSocketTransport::onEvent(
    WebSocketsClient::WebSocketClientEvent callback) {
    client_.onEvent(callback);
}

bool Esp32WebSocketTransport::sendTextFrame(const std::string& frame) {
    if (!configured_ || frame.empty() ||
        frame.size() > kMaximumWebSocketFrameBytes ||
        !client_.isConnected()) {
        return false;
    }
    return client_.sendTXT(frame.c_str(), frame.size());
}

}  // namespace platform
}  // namespace smart_heart
