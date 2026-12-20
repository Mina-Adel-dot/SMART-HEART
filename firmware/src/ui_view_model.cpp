#include "smart_heart/ui_view_model.hpp"

#include <limits>
#include <string>

namespace smart_heart {
namespace ui {
namespace {

std::size_t boundedUtf8Bytes(const std::string& value, std::size_t maximumBytes) {
    std::size_t length = value.size() < maximumBytes ? value.size() : maximumBytes;
    while (length > 0 && length < value.size() &&
           (static_cast<unsigned char>(value[length]) & 0xC0U) == 0x80U) {
        --length;
    }
    return length;
}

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

    const std::size_t previewCount = archive.size() < kInboxPreviewCount
        ? archive.size() : kInboxPreviewCount;
    snapshot.inboxCount = static_cast<std::uint8_t>(previewCount);
    for (std::size_t index = 0; index < previewCount; ++index) {
        const core::Message* message = archive.at(archive.size() - 1 - index);
        if (message == nullptr) continue;
        snapshot.inboxSenders[index] = span(
            message->sender.c_str(), boundedUtf8Bytes(message->sender, 18));
        snapshot.inboxContents[index] = span(
            message->content.c_str(), boundedUtf8Bytes(message->content, 44));
        snapshot.inboxDates[index] = span(
            message->createdAt.c_str(), boundedUtf8Bytes(message->createdAt, 10));
        snapshot.inboxUnread[index] =
            message->delivery != core::DeliveryState::Read;
    }

    // Keep labels aligned with the Cloud quick-action catalog v1.
    snapshot.quickActionLabels[0] = span("THINKING OF YOU", 15);
    snapshot.quickActionLabels[1] = span("I MISS YOU", 10);
    snapshot.quickActionLabels[2] = span("THANK YOU", 9);
    snapshot.quickActionLabels[3] = span("GOOD NIGHT", 10);
    snapshot.quickActionLabels[4] = span("MESSAGE ME", 10);
    return snapshot;
}

}  // namespace ui
}  // namespace smart_heart
