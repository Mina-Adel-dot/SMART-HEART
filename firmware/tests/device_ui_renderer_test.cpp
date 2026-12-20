#include "smart_heart/device_ui_renderer.hpp"

#include <cassert>
#include <cstring>

using namespace smart_heart::ui;

class FakeDisplay : public IDisplaySurface {
public:
    FakeDisplay() : began(false), ended(false), fills(0), texts(0), lastText{0} {}

    void beginFrame(std::uint16_t background) override {
        began = true;
        backgroundColor = background;
    }
    void fillRect(const Rect& rect, std::uint16_t tint) override {
        assert(rect.isValid());
        ++fills;
        lastFillColor = tint;
    }
    void drawText(std::int16_t, std::int16_t, TextSpan text,
                  std::uint16_t, std::uint8_t) override {
        assert(text.data != nullptr);
        assert(text.length > 0);
        ++texts;
        const std::uint16_t count = text.length < sizeof(lastText) - 1
            ? text.length : static_cast<std::uint16_t>(sizeof(lastText) - 1);
        std::memcpy(lastText, text.data, count);
        lastText[count] = '\0';
    }
    void endFrame() override { ended = true; }

    bool began;
    bool ended;
    unsigned int fills;
    unsigned int texts;
    std::uint16_t backgroundColor;
    std::uint16_t lastFillColor;
    char lastText[32];
};

int main() {
    DeviceUiRenderer renderer;
    NavigationState navigation;
    UiSnapshot snapshot;
    snapshot.clockText = {"09:41", 5};
    snapshot.connectionText = {"ONLINE", 6};
    snapshot.isConnected = true;
    snapshot.hasLatestMessage = true;
    snapshot.latestMessage = {"You make every day brighter.", 28};
    snapshot.unreadCount = 2;

    FakeDisplay home;
    renderer.render(navigation, snapshot, home);
    assert(home.began && home.ended);
    assert(home.fills >= 4);
    assert(home.texts >= 7);
    assert(home.backgroundColor == color::kBackground);

    assert(navigation.navigate(NavigationItem::Inbox));
    FakeDisplay inbox;
    renderer.render(navigation, snapshot, inbox);
    assert(inbox.began && inbox.ended);
    assert(inbox.texts >= 8);

    assert(navigation.navigate(NavigationItem::Lighting));
    snapshot.brightnessPercent = 150;  // Renderer must clamp untrusted view data.
    FakeDisplay lighting;
    renderer.render(navigation, snapshot, lighting);
    assert(lighting.began && lighting.ended);
    assert(lighting.fills >= 7);

    assert(navigation.navigate(NavigationItem::QuickActions));
    FakeDisplay actions;
    renderer.render(navigation, snapshot, actions);
    assert(actions.began && actions.ended);
    assert(actions.fills >= 10);
    assert(actions.texts >= 8);

    assert(navigation.navigate(NavigationItem::More));
    FakeDisplay more;
    renderer.render(navigation, snapshot, more);
    assert(more.began && more.ended);
    assert(more.texts >= 8);

    return 0;
}
