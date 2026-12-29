#include "smart_heart/device_ui.hpp"

namespace smart_heart {
namespace ui {

bool Rect::contains(Point point) const {
    if (!isValid()) {
        return false;
    }
    return point.x >= x && point.y >= y &&
        point.x < static_cast<std::int16_t>(x + width) &&
        point.y < static_cast<std::int16_t>(y + height);
}

bool Rect::isValid() const {
    return width > 0 && height > 0;
}

ScreenLayout makeScreenLayout() {
    ScreenLayout layout{};
    layout.header = {0, 0, kViewportWidth, kHeaderHeight};
    layout.navigation = {
        0,
        static_cast<std::int16_t>(kViewportHeight - kNavigationHeight),
        kViewportWidth,
        kNavigationHeight
    };
    layout.content = {
        8,
        static_cast<std::int16_t>(kHeaderHeight + 4),
        static_cast<std::int16_t>(kViewportWidth - 16),
        static_cast<std::int16_t>(kViewportHeight - kHeaderHeight - kNavigationHeight - 8)
    };

    const std::int16_t itemWidth = static_cast<std::int16_t>(
        kViewportWidth / 4);
    for (std::int16_t index = 0; index < 4; ++index) {
        layout.navigationItems[index] = {
            static_cast<std::int16_t>(index * itemWidth),
            layout.navigation.y,
            itemWidth,
            layout.navigation.height
        };
    }
    const std::int16_t actionX[2] = {18, 160};
    const std::int16_t actionY[3] = {50, 94, 138};
    for (std::int16_t index = 0; index < 5; ++index) {
        layout.quickActionItems[index] = {
            actionX[index % 2], actionY[index / 2], 132, 38
        };
    }
    return layout;
}

NavigationItem hitTestNavigation(const ScreenLayout& layout, Point point) {
    for (std::uint8_t index = 0; index < 4; ++index) {
        if (layout.navigationItems[index].contains(point)) {
            return static_cast<NavigationItem>(index + 1);
        }
    }
    return NavigationItem::None;
}

QuickActionItem hitTestQuickAction(const ScreenLayout& layout, Point point) {
    for (std::uint8_t index = 0; index < 5; ++index) {
        if (layout.quickActionItems[index].contains(point)) {
            return static_cast<QuickActionItem>(index + 1);
        }
    }
    return QuickActionItem::None;
}

const char* quickActionIdFor(QuickActionItem item) {
    switch (item) {
        case QuickActionItem::ThinkingOfYou: return "thinking_of_you";
        case QuickActionItem::MissYou: return "miss_you";
        case QuickActionItem::ThankYou: return "thank_you";
        case QuickActionItem::GoodNight: return "good_night";
        case QuickActionItem::MessageMe: return "send_message";
        case QuickActionItem::None:
        default: return nullptr;
    }
}

Screen screenForNavigation(NavigationItem item, Screen current) {
    switch (item) {
        case NavigationItem::Inbox:
            return Screen::Inbox;
        case NavigationItem::QuickActions:
            return Screen::QuickActions;
        case NavigationItem::Lighting:
            return Screen::Lighting;
        case NavigationItem::More:
            return Screen::More;
        case NavigationItem::None:
        default:
            return current;
    }
}

NavigationState::NavigationState() : currentScreen_(Screen::Home) {}

Screen NavigationState::currentScreen() const {
    return currentScreen_;
}

NavigationItem NavigationState::activeNavigationItem() const {
    switch (currentScreen_) {
        case Screen::Inbox:
            return NavigationItem::Inbox;
        case Screen::QuickActions:
            return NavigationItem::QuickActions;
        case Screen::Lighting:
            return NavigationItem::Lighting;
        case Screen::More:
        case Screen::Gallery:
            return NavigationItem::More;
        case Screen::Home:
        default:
            return NavigationItem::None;
    }
}

bool NavigationState::navigate(NavigationItem item) {
    if (item == NavigationItem::None) {
        return false;
    }

    const Screen nextScreen = screenForNavigation(item, currentScreen_);
    if (nextScreen == currentScreen_) {
        return false;
    }

    currentScreen_ = nextScreen;
    return true;
}

bool NavigationState::openGallery() {
    if (currentScreen_ == Screen::Gallery) return false;
    currentScreen_ = Screen::Gallery;
    return true;
}

bool NavigationState::handleTouch(Point point) {
    const NavigationItem item = hitTestNavigation(makeScreenLayout(), point);
    return navigate(item);
}

bool NavigationState::goHome() {
    if (currentScreen_ == Screen::Home) {
        return false;
    }

    currentScreen_ = Screen::Home;
    return true;
}

}  // namespace ui
}  // namespace smart_heart
