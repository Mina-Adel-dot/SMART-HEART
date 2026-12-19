#pragma once

#include "smart_heart/device_connection_config.hpp"
#include "smart_heart/quick_action_outbox.hpp"

#include <WebSocketsClient.h>

namespace smart_heart {
namespace platform {

class Esp32WebSocketTransport : public core::IQuickActionFrameTransport {
public:
    Esp32WebSocketTransport();

    // Requires a complete device credential and a trusted CA certificate.
    // Fails closed when any connection material is missing or malformed.
    bool begin(const core::DeviceConnectionConfig& config);
    void loop();
    bool isConnected() const;
    void disconnect();
    void onEvent(WebSocketsClient::WebSocketClientEvent callback);

    bool sendTextFrame(const std::string& frame) override;

private:
    core::DeviceConnectionConfig config_;
    WebSocketsClient client_;
    bool configured_;
};

}  // namespace platform
}  // namespace smart_heart
