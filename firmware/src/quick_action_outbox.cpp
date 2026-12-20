#include "smart_heart/quick_action_outbox.hpp"

namespace smart_heart {
namespace core {

QuickActionOutbox::QuickActionOutbox(
    QuickActionQueue& queue,
    IQuickActionFrameTransport& transport)
    : queue_(queue), transport_(transport) {}

QuickActionQueueStatus QuickActionOutbox::enqueue(const QuickActionEvent& event) {
    return queue_.enqueue(event);
}

QuickActionDispatchStatus QuickActionOutbox::dispatchNext() {
    QuickActionEvent event;
    if (!queue_.peek(event)) {
        return QuickActionDispatchStatus::Empty;
    }

    std::string frame;
    if (!encodeQuickActionFrame(event, frame)) {
        return QuickActionDispatchStatus::InvalidEvent;
    }

    return transport_.sendTextFrame(frame)
        ? QuickActionDispatchStatus::Sent
        : QuickActionDispatchStatus::TransportError;
}

QuickActionQueueStatus QuickActionOutbox::acknowledgeAccepted(
    const std::string& eventId) {
    // The caller must invoke this only after parsing and validating a
    // device.quick_action.accepted frame from the authenticated Cloud session.
    return queue_.acknowledge(eventId);
}

bool QuickActionOutbox::sendFrame(const std::string& frame) {
    return transport_.sendTextFrame(frame);
}

}  // namespace core
}  // namespace smart_heart
