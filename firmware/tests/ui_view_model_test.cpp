#include "smart_heart/ui_view_model.hpp"

#include <cassert>
#include <cstring>

using namespace smart_heart;

namespace {

core::Message makeMessage(const char* id, const char* content,
                          core::DeliveryState delivery) {
    core::Message message;
    message.eventId = id;
    message.deviceId = "device-001";
    message.messageId = id;
    message.createdAt = "2026-12-20T10:00:00Z";
    message.sender = "owner";
    message.content = content;
    message.delivery = delivery;
    return message;
}

}  // namespace

int main() {
    ui::UiViewModel viewModel;
    core::MessageArchive archive;
    core::LightingConfig lighting;
    lighting.brightnessPercent = 73;

    ui::UiSnapshot empty = viewModel.build(archive, lighting, false,
                                            {"12:34", 5});
    assert(!empty.hasLatestMessage);
    assert(empty.latestMessage.data == nullptr);
    assert(empty.unreadCount == 0);
    assert(!empty.isConnected);
    assert(std::strcmp(empty.connectionText.data, "OFFLINE") == 0);
    assert(empty.brightnessPercent == 73);
    assert(std::strcmp(empty.quickActionLabels[0].data, "THINKING OF YOU") == 0);
    assert(std::strcmp(empty.quickActionLabels[4].data, "MESSAGE ME") == 0);

    assert(archive.insert(makeMessage("00000000-0000-4000-8000-000000000001", "First memory",
                                      core::DeliveryState::Pending)) ==
           core::ArchiveInsertResult::Inserted);
    assert(archive.insert(makeMessage("00000000-0000-4000-8000-000000000002", "Second memory",
                                      core::DeliveryState::Delivered)) ==
           core::ArchiveInsertResult::Inserted);
    assert(archive.insert(makeMessage("00000000-0000-4000-8000-000000000003", "Third memory",
                                      core::DeliveryState::Read)) ==
           core::ArchiveInsertResult::Inserted);

    ui::UiSnapshot populated = viewModel.build(archive, lighting, true,
                                                 {"08:45", 5});
    assert(populated.hasLatestMessage);
    assert(populated.latestMessage.length == 12);
    assert(std::strncmp(populated.latestMessage.data, "Third memory", 12) == 0);
    assert(populated.inboxCount == 3);
    assert(std::strncmp(populated.inboxSenders[0].data, "owner", 5) == 0);
    assert(std::strncmp(populated.inboxContents[0].data, "Third memory", 12) == 0);
    assert(std::strncmp(populated.inboxDates[0].data, "2026-12-20", 10) == 0);
    assert(!populated.inboxUnread[0]);
    assert(populated.inboxUnread[1]);
    assert(populated.inboxUnread[2]);
    assert(populated.unreadCount == 2);
    assert(populated.isConnected);
    assert(std::strcmp(populated.connectionText.data, "ONLINE") == 0);
    assert(std::strcmp(populated.clockText.data, "08:45") == 0);

    assert(archive.markDelivered("00000000-0000-4000-8000-000000000001"));
    assert(archive.markRead("00000000-0000-4000-8000-000000000001"));
    ui::UiSnapshot read = viewModel.build(archive, lighting, true,
                                           {"08:46", 5});
    assert(read.unreadCount == 1);
    assert(std::strncmp(read.latestMessage.data, "Third memory", 12) == 0);


    core::MessageArchive longArchive;
    core::Message longMessage = makeMessage(
        "00000000-0000-4000-8000-000000000004", "short", core::DeliveryState::Delivered);
    longMessage.sender = "a-very-long-sender-name-for-preview";
    longMessage.content = std::string(21, 'x');
    for (int index = 0; index < 30; ++index) {
        longMessage.content += "\xC3\xA9";
    }
    assert(longArchive.insert(longMessage) == core::ArchiveInsertResult::Inserted);
    ui::UiSnapshot bounded = viewModel.build(
        longArchive, lighting, false, {"08:47", 5});
    assert(bounded.inboxSenders[0].length == 18);
    assert(bounded.inboxContents[0].length == 43);
    assert(bounded.latestMessage.length == 59);
    assert(static_cast<unsigned char>(bounded.latestMessage.data[58]) == 0xA9);
    assert(static_cast<unsigned char>(bounded.latestMessage.data[59]) == 0xC3);
    // The preview ends before the next UTF-8 lead byte, never mid-codepoint.
    assert(static_cast<unsigned char>(bounded.inboxContents[0].data[42]) == 0xA9);
    assert(static_cast<unsigned char>(bounded.inboxContents[0].data[43]) == 0xC3);

    return 0;
}
