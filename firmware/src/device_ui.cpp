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

}  // namespace ui
}  // namespace smart_heart
