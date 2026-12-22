#include "smart_heart/device_ui.hpp"

#include <cassert>
#include <cstring>

using namespace smart_heart::ui;

int main() {
    const ScreenLayout layout = makeScreenLayout();

    assert(layout.header.x == 0);
    assert(layout.header.y == 0);
    assert(layout.header.width == 320);
    assert(layout.header.height == 32);

    assert(layout.navigation.x == 0);
    assert(layout.navigation.y == 192);
    assert(layout.navigation.width == 320);
    assert(layout.navigation.height == 48);

    assert(layout.content.isValid());
    assert(layout.content.y >= layout.header.y + layout.header.height);
    assert(layout.content.y + layout.content.height <= layout.navigation.y);

    for (int index = 0; index < 5; ++index) {
        const Rect& target = layout.navigationItems[index];
        assert(target.isValid());
        assert(target.width == 64);
        assert(target.x == index * 64);
        assert(target.height >= kMinimumTouchTarget);
        assert(target.y == layout.navigation.y);
        assert(target.y + target.height == kViewportHeight);
    }

    assert(hitTestNavigation(layout, {10, 200}) == NavigationItem::Inbox);
    assert(hitTestQuickAction(layout, {20, 55}) == QuickActionItem::ThinkingOfYou);
    assert(hitTestQuickAction(layout, {170, 55}) == QuickActionItem::MissYou);
    assert(hitTestQuickAction(layout, {20, 100}) == QuickActionItem::ThankYou);
    assert(hitTestQuickAction(layout, {170, 100}) == QuickActionItem::GoodNight);
    assert(hitTestQuickAction(layout, {20, 145}) == QuickActionItem::MessageMe);
    assert(hitTestQuickAction(layout, {150, 190}) == QuickActionItem::None);
    assert(std::strcmp(quickActionIdFor(QuickActionItem::ThinkingOfYou), "thinking_of_you") == 0);
    assert(std::strcmp(quickActionIdFor(QuickActionItem::MissYou), "miss_you") == 0);
    assert(std::strcmp(quickActionIdFor(QuickActionItem::ThankYou), "thank_you") == 0);
    assert(std::strcmp(quickActionIdFor(QuickActionItem::GoodNight), "good_night") == 0);
    assert(std::strcmp(quickActionIdFor(QuickActionItem::MessageMe), "send_message") == 0);
    assert(quickActionIdFor(QuickActionItem::None) == nullptr);
    assert(hitTestNavigation(layout, {96, 200}) == NavigationItem::Gallery);
    assert(hitTestNavigation(layout, {160, 200}) == NavigationItem::QuickActions);
    assert(hitTestNavigation(layout, {224, 200}) == NavigationItem::Lighting);
    assert(hitTestNavigation(layout, {288, 200}) == NavigationItem::More);
    assert(hitTestNavigation(layout, {319, 239}) == NavigationItem::More);
    assert(hitTestNavigation(layout, {320, 200}) == NavigationItem::None);
    assert(hitTestNavigation(layout, {100, 191}) == NavigationItem::None);

    assert(screenForNavigation(NavigationItem::Inbox, Screen::Home) == Screen::Inbox);
    assert(screenForNavigation(NavigationItem::Gallery, Screen::Home) == Screen::Gallery);
    assert(screenForNavigation(NavigationItem::QuickActions, Screen::Home) == Screen::QuickActions);
    assert(screenForNavigation(NavigationItem::Lighting, Screen::Home) == Screen::Lighting);
    assert(screenForNavigation(NavigationItem::More, Screen::Home) == Screen::More);
    assert(screenForNavigation(NavigationItem::None, Screen::Inbox) == Screen::Inbox);

    NavigationState navigation;
    assert(navigation.currentScreen() == Screen::Home);
    assert(navigation.activeNavigationItem() == NavigationItem::None);
    assert(!navigation.goHome());
    assert(!navigation.navigate(NavigationItem::None));

    assert(navigation.navigate(NavigationItem::Inbox));
    assert(navigation.currentScreen() == Screen::Inbox);
    assert(navigation.activeNavigationItem() == NavigationItem::Inbox);
    assert(!navigation.navigate(NavigationItem::Inbox));

    assert(navigation.navigate(NavigationItem::Gallery));
    assert(navigation.currentScreen() == Screen::Gallery);
    assert(navigation.activeNavigationItem() == NavigationItem::Gallery);

    assert(navigation.navigate(NavigationItem::Lighting));
    assert(navigation.currentScreen() == Screen::Lighting);
    assert(navigation.activeNavigationItem() == NavigationItem::Lighting);

    assert(navigation.navigate(NavigationItem::More));
    assert(navigation.activeNavigationItem() == NavigationItem::More);
    assert(navigation.goHome());
    assert(navigation.currentScreen() == Screen::Home);
    assert(navigation.activeNavigationItem() == NavigationItem::None);
    assert(!navigation.goHome());


    // Touch-driven navigation uses the same half-open hit regions as layout tests.
    NavigationState touchNavigation;
    assert(!touchNavigation.handleTouch({10, 191}));
    assert(touchNavigation.handleTouch({10, 200}));
    assert(touchNavigation.currentScreen() == Screen::Inbox);
    assert(!touchNavigation.handleTouch({10, 200}));
    assert(touchNavigation.handleTouch({96, 200}));
    assert(touchNavigation.currentScreen() == Screen::Gallery);
    assert(touchNavigation.handleTouch({288, 200}));
    assert(touchNavigation.currentScreen() == Screen::More);
    assert(!touchNavigation.handleTouch({320, 200}));

    const Rect invalid{0, 0, 0, 20};
    assert(!invalid.isValid());
    assert(!invalid.contains({0, 0}));
    return 0;
}
