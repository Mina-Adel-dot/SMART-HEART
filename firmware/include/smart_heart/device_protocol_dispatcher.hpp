#pragma once

#include "smart_heart/device_configuration.hpp"
#include "smart_heart/incoming_message_handler.hpp"
#include "smart_heart/quick_action_outbox.hpp"

#include <cstdint>
#include <string>

namespace smart_heart {
namespace core {

struct DeviceMediaCommand {
    std::string eventId;
    std::string deviceId;
    std::string mediaId;
    std::string mimeType;
    std::uint32_t sizeBytes = 0;
    std::string sha256;
    std::string createdAt;
    std::string downloadPath;
};

enum class MediaCommandResult {
    Displayed,
    Failed,
    Deferred
};

class IDeviceMediaCommandHandler {
public:
    virtual ~IDeviceMediaCommandHandler() {}
    virtual MediaCommandResult handle(
        const DeviceMediaCommand& command,
        const std::string& receivedAt) = 0;
};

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
    MediaDisplayed,
    MediaFailed,
    MediaAckPending,
    MediaDeferred,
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
        DeviceConfigurationManager* configurationManager = nullptr,
        IDeviceMediaCommandHandler* mediaCommandHandler = nullptr);

    DeviceFrameStatus handleFrame(
        const std::string& frame,
        const std::string& receivedAt);

private:
    std::string deviceId_;
    IncomingMessageHandler& incomingMessages_;
    QuickActionOutbox& quickActions_;
    DeviceConfigurationManager* configurationManager_;
    IDeviceMediaCommandHandler* mediaCommandHandler_;
};

}  // namespace core
}  // namespace smart_heart
