#include "smart_heart/ui_view_model.hpp"

#include <limits>

namespace smart_heart {
namespace ui {
namespace {

TextSpan span(const char* data, std::size_t length) {
    TextSpan result;
    result.data = data;
    result.length = static_cast<std::uint16_t>(
        length > std::numeric_limits<std::uint16_t>::max()
            ? std::numeric_limits<std::uint16_t>::max() : length);
    return result;
}

}  // namespace

UiSnapshot UiViewModel::build(const core::MessageArchive& archive,
                              const core::LightingConfig& lighting,
                              bool connected,
                              TextSpan clockText) const {
    UiSnapshot snapshot{};
    snapshot.clockText = clockText;
    snapshot.isConnected = connected;
    snapshot.connectionText = connected
        ? span("ONLINE", 6) : span("OFFLINE", 7);
    snapshot.brightnessPercent = lighting.brightnessPercent;

    const core::Message* latest = archive.size() == 0
        ? nullptr : archive.at(archive.size() - 1);
    if (latest != nullptr && !latest->content.empty()) {
        snapshot.latestMessage = span(latest->content.c_str(),
                                       latest->content.size());
        snapshot.hasLatestMessage = true;
    }

    std::size_t unread = 0;
    for (std::size_t index = 0; index < archive.size(); ++index) {
        const core::Message* message = archive.at(index);
        if (message != nullptr &&
            message->delivery != core::DeliveryState::Read) {
            ++unread;
        }
    }
    snapshot.unreadCount = static_cast<std::uint16_t>(
        unread > std::numeric_limits<std::uint16_t>::max()
            ? std::numeric_limits<std::uint16_t>::max() : unread);

    // Keep labels aligned with the Cloud quick-action catalog v1.
    snapshot.quickActionLabels[0] = span("THINKING OF YOU", 15);
    snapshot.quickActionLabels[1] = span("I MISS YOU", 10);
    snapshot.quickActionLabels[2] = span("THANK YOU", 10);
    snapshot.quickActionLabels[3] = span("GOOD NIGHT", 10);
    snapshot.quickActionLabels[4] = span("MESSAGE ME", 10);
    return snapshot;
}

}  // namespace ui
}  // namespace smart_heart
