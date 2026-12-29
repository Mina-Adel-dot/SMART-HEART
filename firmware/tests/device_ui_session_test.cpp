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

    // Release and navigate to Quick Actions.
    assert(!session.updateTouch(false, inboxPoint, calibration, 140));
    assert(!session.updateTouch(false, inboxPoint, calibration, 170));
    const ui::RawTouchPoint actionsNavPoint{413, 903};
    assert(!session.updateTouch(true, actionsNavPoint, calibration, 180));
    assert(session.updateTouch(true, actionsNavPoint, calibration, 210));
    assert(session.navigation().currentScreen() == ui::Screen::QuickActions);
    assert(session.takeQuickAction() == ui::QuickActionItem::None);

    // Touching an action tile emits one typed event, without changing screens.
    assert(!session.updateTouch(false, actionsNavPoint, calibration, 220));
    assert(!session.updateTouch(false, actionsNavPoint, calibration, 250));
    const ui::RawTouchPoint thinkingOfYou{363, 431};
    assert(!session.updateTouch(true, thinkingOfYou, calibration, 260));
    assert(!session.updateTouch(true, thinkingOfYou, calibration, 290));
    assert(session.navigation().currentScreen() == ui::Screen::QuickActions);
    assert(session.takeQuickAction() == ui::QuickActionItem::ThinkingOfYou);
    assert(session.takeQuickAction() == ui::QuickActionItem::None);

    // A different tile produces a different typed event.
    assert(!session.updateTouch(false, thinkingOfYou, calibration, 300));
    assert(!session.updateTouch(false, thinkingOfYou, calibration, 330));
    const ui::RawTouchPoint messageMe{363, 725};
    assert(!session.updateTouch(true, messageMe, calibration, 340));
    assert(!session.updateTouch(true, messageMe, calibration, 370));
    assert(session.takeQuickAction() == ui::QuickActionItem::MessageMe);

    // Release, then navigate to More.
    assert(!session.updateTouch(false, messageMe, calibration, 380));
    assert(!session.updateTouch(false, messageMe, calibration, 410));
    const ui::RawTouchPoint morePoint{884, 903};
    assert(!session.updateTouch(true, morePoint, calibration, 420));
    assert(session.updateTouch(true, morePoint, calibration, 450));
    assert(session.navigation().currentScreen() == ui::Screen::More);

    // The More screen opens the local gallery and touch zones browse its images.
    assert(!session.updateTouch(false, morePoint, calibration, 460));
    assert(!session.updateTouch(false, morePoint, calibration, 490));
    const ui::RawTouchPoint galleryOpen{500, 500};
    assert(!session.updateTouch(true, galleryOpen, calibration, 500));
    assert(session.updateTouch(true, galleryOpen, calibration, 530));
    assert(session.navigation().currentScreen() == ui::Screen::Gallery);
    assert(session.takeGalleryOpenRequest());
    assert(!session.takeGalleryOpenRequest());
    assert(!session.updateTouch(false, galleryOpen, calibration, 540));
    assert(!session.updateTouch(false, galleryOpen, calibration, 570));
    const ui::RawTouchPoint galleryNext{850, 500};
    assert(!session.updateTouch(true, galleryNext, calibration, 580));
    assert(!session.updateTouch(true, galleryNext, calibration, 610));
    assert(session.takeGalleryDelta() == 1);
    assert(session.takeGalleryDelta() == 0);
    assert(!session.updateTouch(false, galleryNext, calibration, 620));
    assert(!session.updateTouch(false, galleryNext, calibration, 650));
    const ui::RawTouchPoint galleryPrevious{300, 500};
    assert(!session.updateTouch(true, galleryPrevious, calibration, 660));
    assert(!session.updateTouch(true, galleryPrevious, calibration, 690));
    assert(session.takeGalleryDelta() == -1);

    // Invalid calibration samples cannot activate a stale coordinate.
    const ui::TouchCalibration invalid{
        100, 100, 200, 1000, ui::DisplayRotation::Deg0
    };
    assert(!session.updateTouch(true, inboxPoint, invalid, 700));
    assert(session.navigation().currentScreen() == ui::Screen::Gallery);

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
