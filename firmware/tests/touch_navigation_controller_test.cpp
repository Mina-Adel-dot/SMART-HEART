#include "smart_heart/touch_navigation_controller.hpp"

#include <cassert>
#include <cstdint>
#include <limits>

using namespace smart_heart::ui;

int main() {
    NavigationState navigation;
    TouchNavigationController touch(30);

    assert(touch.debounceMs() == 30);
    assert(!touch.isPressed());

    // A short contact bounce must not activate a navigation item.
    assert(!touch.update(true, {20, 210}, 100, navigation));
    assert(!touch.update(false, {20, 210}, 110, navigation));
    assert(!touch.update(true, {20, 210}, 115, navigation));
    assert(!touch.update(true, {20, 210}, 144, navigation));
    assert(!touch.isPressed());
    assert(navigation.currentScreen() == Screen::Home);

    // A stable press is accepted after the debounce interval.
    assert(touch.update(true, {20, 210}, 145, navigation));
    assert(touch.isPressed());
    assert(navigation.currentScreen() == Screen::Inbox);

    // Holding the same contact cannot repeat the action.
    assert(!touch.update(true, {100, 210}, 200, navigation));
    assert(navigation.currentScreen() == Screen::Inbox);

    // Release is also debounced.
    assert(!touch.update(false, {100, 210}, 210, navigation));
    assert(touch.isPressed());
    assert(!touch.update(false, {100, 210}, 239, navigation));
    assert(touch.isPressed());
    assert(!touch.update(false, {100, 210}, 240, navigation));
    assert(!touch.isPressed());

    // A second distinct press can navigate to another screen.
    assert(!touch.update(true, {288, 210}, 250, navigation));
    assert(touch.update(true, {288, 210}, 280, navigation));
    assert(navigation.currentScreen() == Screen::More);

    // Presses outside navigation do not change screens.
    assert(!touch.update(false, {288, 210}, 281, navigation));
    assert(!touch.update(false, {288, 210}, 311, navigation));
    assert(!touch.update(true, {120, 100}, 320, navigation));
    assert(!touch.update(true, {120, 100}, 350, navigation));
    assert(navigation.currentScreen() == Screen::More);

    // Unsigned elapsed-time comparison remains valid across millis() rollover.
    NavigationState rolloverNavigation;
    TouchNavigationController rolloverTouch(30);
    const std::uint32_t nearWrap =
        std::numeric_limits<std::uint32_t>::max() - 10U;
    assert(!rolloverTouch.update(true, {160, 210}, nearWrap,
                                 rolloverNavigation));
    assert(rolloverTouch.update(true, {160, 210}, 19U,
                                rolloverNavigation));
    assert(rolloverNavigation.currentScreen() == Screen::QuickActions);

    // A zero debounce interval is deterministic and accepts the first sample.
    NavigationState immediateNavigation;
    TouchNavigationController immediateTouch(0);
    assert(immediateTouch.update(true, {220, 210}, 0, immediateNavigation));
    assert(immediateNavigation.currentScreen() == Screen::Lighting);

    return 0;
}
