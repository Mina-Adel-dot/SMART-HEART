#include "smart_heart/device_ui_session.hpp"

#include <cassert>
#include <cstring>

using namespace smart_heart;

class SessionFakeDisplay : public ui::IDisplaySurface {
public:
    SessionFakeDisplay() : began(false), ended(false), fills(0), texts(0) {}

    void beginFrame(std::uint16_t) override { began = true; }
    void fillRect(const ui::Rect& rect, std::uint16_t) override {
        assert(rect.isValid());
        ++fills;
    }
    void drawText(std::int16_t, std::int16_t, ui::TextSpan text,
                  std::uint16_t, std::uint8_t) override {
        assert(text.data != nullptr);
        assert(text.length > 0);
        ++texts;
    }
    void endFrame() override { ended = true; }

    bool began;
    bool ended;
    unsigned int fills;
    unsigned int texts;
};

int main() {
    ui::DeviceUiSession session(30);
    const ui::TouchCalibration calibration{
        100, 1100, 200, 1000, ui::DisplayRotation::Deg0
    };

    // Raw coordinates map to the Inbox navigation target.
    const ui::RawTouchPoint inboxPoint{163, 903};
    assert(!session.updateTouch(true, inboxPoint, calibration, 100));
    assert(session.navigation().currentScreen() == ui::Screen::Home);
    assert(session.updateTouch(true, inboxPoint, calibration, 130));
    assert(session.navigation().currentScreen() == ui::Screen::Inbox);

    // Release and press another navigation target.
    assert(!session.updateTouch(false, inboxPoint, calibration, 140));
    assert(!session.updateTouch(false, inboxPoint, calibration, 170));
    const ui::RawTouchPoint morePoint{884, 903};
    assert(!session.updateTouch(true, morePoint, calibration, 180));
    assert(session.updateTouch(true, morePoint, calibration, 210));
    assert(session.navigation().currentScreen() == ui::Screen::More);

    // Invalid calibration samples cannot activate a stale coordinate.
    const ui::TouchCalibration invalid{
        100, 100, 200, 1000, ui::DisplayRotation::Deg0
    };
    assert(!session.updateTouch(true, inboxPoint, invalid, 220));
    assert(session.navigation().currentScreen() == ui::Screen::More);

    core::MessageArchive archive;
    core::LightingConfig lighting;
    SessionFakeDisplay display;
    session.render(archive, lighting, false, {"12:34", 5}, display);
    assert(display.began && display.ended);
    assert(display.fills >= 4);
    assert(display.texts >= 7);

    assert(session.navigation().goHome());
    assert(session.navigation().currentScreen() == ui::Screen::Home);
    return 0;
}
