#pragma once

#include "smart_heart/quick_action_queue.hpp"

#include <string>

namespace smart_heart {
namespace core {

// Narrow transport boundary. The network adapter owns WebSocket connection,
// authentication, reconnect/backoff, and parsing of Cloud acknowledgements.
class IQuickActionFrameTransport {
public:
    virtual ~IQuickActionFrameTransport() {}
    virtual bool sendTextFrame(const std::string& frame) = 0;
};

enum class QuickActionDispatchStatus {
    Sent,
    Empty,
    InvalidEvent,
    TransportError,
    QueueError
};

// Coordinates durable queue delivery without coupling the core to Wi-Fi or
// WebSocket libraries. A sent frame remains queued until Cloud acceptance.
class QuickActionOutbox {
public:
    QuickActionOutbox(QuickActionQueue& queue, IQuickActionFrameTransport& transport);

    QuickActionQueueStatus enqueue(const QuickActionEvent& event);
    QuickActionDispatchStatus dispatchNext();
    QuickActionQueueStatus acknowledgeAccepted(const std::string& eventId);
    bool sendFrame(const std::string& frame);

private:
    QuickActionQueue& queue_;
    IQuickActionFrameTransport& transport_;
};

}  // namespace core
}  // namespace smart_heart
