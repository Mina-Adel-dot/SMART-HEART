#pragma once

#include <cstdint>

namespace smart_heart {
namespace ui {

constexpr std::int16_t kViewportWidth = 320;
constexpr std::int16_t kViewportHeight = 240;
constexpr std::int16_t kHeaderHeight = 32;
constexpr std::int16_t kNavigationHeight = 48;
constexpr std::int16_t kMinimumTouchTarget = 36;

struct Point {
    std::int16_t x = 0;
    std::int16_t y = 0;
};

struct Rect {
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t width = 0;
    std::int16_t height = 0;

    bool contains(Point point) const;
    bool isValid() const;
};

enum class Screen : std::uint8_t {
    Home,
    Inbox,
    QuickActions,
    Lighting,
    More,
    Gallery
};

enum class QuickActionItem : std::uint8_t {
    None,
    ThinkingOfYou,
    MissYou,
    ThankYou,
    GoodNight,
    MessageMe
};

enum class NavigationItem : std::uint8_t {
    None,
    Inbox,
    QuickActions,
    Lighting,
    More
};

struct ScreenLayout {
    Rect header;
    Rect content;
    Rect navigation;
    Rect navigationItems[4];
    Rect quickActionItems[5];
};

ScreenLayout makeScreenLayout();
NavigationItem hitTestNavigation(const ScreenLayout& layout, Point point);
QuickActionItem hitTestQuickAction(const ScreenLayout& layout, Point point);
const char* quickActionIdFor(QuickActionItem item);
Screen screenForNavigation(NavigationItem item, Screen current);

// Platform-independent navigation state. Rendering and touch drivers remain
// separate so this state machine can be tested without ESP32 hardware.
class NavigationState {
public:
    NavigationState();

    Screen currentScreen() const;
    NavigationItem activeNavigationItem() const;

    // Returns true only when a valid item changes the current screen.
    bool navigate(NavigationItem item);

    // Returns true when Back leaves a non-Home screen.
    bool goHome();

    // Opens the local photo gallery from the More screen.
    bool openGallery();

    // Handles a logical landscape tap on the bottom navigation bar.
    bool handleTouch(Point point);

private:
    Screen currentScreen_;
};

}  // namespace ui
}  // namespace smart_heart
