#pragma once

#include "smart_heart/device_configuration.hpp"
#include "smart_heart/incoming_message_handler.hpp"
#include "smart_heart/quick_action_outbox.hpp"

#include <string>

namespace smart_heart {
namespace core {

enum class DeviceFrameStatus {
    MessageAccepted,
    MessagePersistedAckPending,
    QuickActionAccepted,
    DuplicateQuickActionAcceptance,
    RemoteError,
    InvalidJson,
    InvalidFrame,
    WrongDevice,
    InvalidTimestamp,
    MessageRejected,
    QueueUpdateFailed,
    ConfigurationApplied,
    DuplicateConfiguration,
    StaleConfiguration,
    ConfigurationRejected,
    ConfigurationAckPending,
    UnsupportedFrame
};

// Decodes only the versioned Cloud-to-device protocol frames. The caller must
// pass a synchronized UTC receipt timestamp for command.message frames.
class DeviceProtocolDispatcher {
public:
    DeviceProtocolDispatcher(
        const std::string& deviceId,
        IncomingMessageHandler& incomingMessages,
        QuickActionOutbox& quickActions,
        DeviceConfigurationManager* configurationManager = nullptr);

    DeviceFrameStatus handleFrame(
        const std::string& frame,
        const std::string& receivedAt);

private:
    std::string deviceId_;
    IncomingMessageHandler& incomingMessages_;
    QuickActionOutbox& quickActions_;
    DeviceConfigurationManager* configurationManager_;
};

}  // namespace core
}  // namespace smart_heart
