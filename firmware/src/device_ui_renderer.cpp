#include "smart_heart/device_ui_renderer.hpp"

#include <cstdio>
#include <cstring>

namespace smart_heart {
namespace ui {
namespace {

TextSpan literal(const char* value, std::uint16_t length) {
    TextSpan span;
    span.data = value;
    span.length = length;
    return span;
}

TextSpan safeText(TextSpan value, TextSpan fallback) {
    return value.data != nullptr && value.length > 0 ? value : fallback;
}

void drawLabel(IDisplaySurface& display, std::int16_t x, std::int16_t y,
               const char* value, std::uint16_t length,
               std::uint16_t tint = color::kText, std::uint8_t scale = 1) {
    display.drawText(x, y, literal(value, length), tint, scale);
}

}  // namespace

TextSpan DeviceUiRenderer::screenTitle(Screen screen) {
    switch (screen) {
        case Screen::Inbox: return literal("INBOX", 5);
        case Screen::QuickActions: return literal("QUICK ACTIONS", 13);
        case Screen::Lighting: return literal("LIGHTING STUDIO", 15);
        case Screen::More: return literal("DEVICE", 6);
        case Screen::Gallery: return literal("PHOTO GALLERY", 13);
        case Screen::Home:
        default: return literal("SMART HEART", 11);
    }
}

void DeviceUiRenderer::drawHeader(Screen screen, const UiSnapshot& snapshot,
                                  IDisplaySurface& display) {
    const ScreenLayout layout = makeScreenLayout();
    display.fillRect(layout.header, color::kSurface);
    display.drawText(10, 9, screenTitle(screen), color::kText, 1);

    const TextSpan clock = safeText(snapshot.clockText, literal("--:--", 5));
    display.drawText(206, 9, clock, color::kMuted, 1);
    const std::uint16_t statusColor = snapshot.isConnected
        ? color::kSuccess : color::kWarning;
    display.fillRect({292, 10, 8, 8}, statusColor);
    const TextSpan status = safeText(snapshot.connectionText,
        snapshot.isConnected ? literal("ONLINE", 6) : literal("OFFLINE", 7));
    display.drawText(264, 21, status, color::kMuted, 1);
}

void DeviceUiRenderer::drawNavigation(NavigationItem active,
                                      IDisplaySurface& display) {
    const ScreenLayout layout = makeScreenLayout();
    display.fillRect(layout.navigation, color::kSurface);
    const char* labels[4] = {"INBOX", "ACTIONS", "LIGHT", "MORE"};
    const std::uint16_t lengths[4] = {5, 7, 5, 4};
    for (std::uint8_t i = 0; i < 4; ++i) {
        const bool selected = static_cast<std::uint8_t>(active) ==
            static_cast<std::uint8_t>(i + 1);
        const Rect& item = layout.navigationItems[i];
        if (selected) {
            display.fillRect({static_cast<std::int16_t>(item.x + 4),
                              static_cast<std::int16_t>(item.y + 4),
                              static_cast<std::int16_t>(item.width - 8), 40},
                             color::kSurfaceRaised);
        }
        drawLabel(display, static_cast<std::int16_t>(item.x + 12),
                  static_cast<std::int16_t>(item.y + 20), labels[i], lengths[i],
                  selected ? color::kAccent : color::kMuted);
    }
}

void DeviceUiRenderer::drawContent(Screen screen, const UiSnapshot& snapshot,
                                   IDisplaySurface& display) {
    const ScreenLayout layout = makeScreenLayout();
    const Rect& area = layout.content;
    display.fillRect(area, color::kBackground);

    switch (screen) {
        case Screen::Home: {
            drawLabel(display, 18, 54, "A LITTLE MEMORY, ALWAYS CLOSE", 29,
                      color::kMuted);
            if (snapshot.hasLatestMessage) {
                drawLabel(display, 18, 88, "LATEST MESSAGE", 14, color::kAccent);
                display.drawText(18, 112, safeText(snapshot.latestMessage, literal("No message available.", 21)), color::kText, 1);
            } else {
                drawLabel(display, 18, 100, "Your memories will appear here.", 31);
            }
            drawLabel(display, 18, 160, "UNREAD", 6, color::kMuted);
            display.drawText(78, 160,
                literal(snapshot.unreadCount == 0 ? "0" : "NEW", 
                        snapshot.unreadCount == 0 ? 1 : 3),
                color::kAccent, 1);
            break;
        }
        case Screen::Inbox:
            drawLabel(display, 18, 44, "RECENT MEMORIES", 15, color::kAccent);
            if (snapshot.inboxCount == 0) {
                drawLabel(display, 18, 86, "No messages yet.", 16, color::kMuted);
            } else {
                for (std::uint8_t i = 0; i < snapshot.inboxCount; ++i) {
                    const std::int16_t y = static_cast<std::int16_t>(52 + i * 43);
                    display.fillRect({14, y, 292, 39}, color::kSurface);
                    display.fillRect({22, static_cast<std::int16_t>(y + 8), 6, 6},
                        snapshot.inboxUnread[i] ? color::kAccent : color::kMuted);
                    display.drawText(36, static_cast<std::int16_t>(y + 5),
                        safeText(snapshot.inboxSenders[i], literal("Someone", 7)),
                        color::kText, 1);
                    display.drawText(226, static_cast<std::int16_t>(y + 5),
                        safeText(snapshot.inboxDates[i], literal(" ", 1)),
                        color::kMuted, 1);
                    display.drawText(36, static_cast<std::int16_t>(y + 22),
                        safeText(snapshot.inboxContents[i], literal("Message unavailable", 19)),
                        color::kMuted, 1);
                }
            }
            break;
        case Screen::QuickActions:
            for (std::uint8_t i = 0; i < 5; ++i) {
                const std::int16_t x = static_cast<std::int16_t>(18 + (i % 2) * 142);
                const std::int16_t y = static_cast<std::int16_t>(50 + (i / 2) * 44);
                display.fillRect({x, y, 132, 38}, color::kSurface);
                const TextSpan label = safeText(snapshot.quickActionLabels[i],
                    literal("SEND A HEART", 12));
                display.drawText(static_cast<std::int16_t>(x + 10),
                                 static_cast<std::int16_t>(y + 15), label,
                                 color::kText, 1);
            }
            break;
        case Screen::Lighting: {
            drawLabel(display, 18, 56, "BRIGHTNESS", 10, color::kAccent);
            display.fillRect({18, 94, 284, 14}, color::kTrack);
            const std::uint8_t bounded = snapshot.brightnessPercent > 100
                ? 100 : snapshot.brightnessPercent;
            const std::int16_t width = static_cast<std::int16_t>(
                (284U * bounded) / 100U);
            if (width > 0) {
                display.fillRect({18, 94, width, 14}, color::kAccent);
            }
            drawLabel(display, 18, 128, "PREVIEW", 7, color::kMuted);
            drawLabel(display, 18, 154, "Choose a preset in the companion app.", 37);
            break;
        }
        case Screen::More:
            drawLabel(display, 18, 48, "DEVICE HEALTH", 13, color::kAccent);
            drawLabel(display, 18, 72, "Connection", 10, color::kMuted);
            display.drawText(126, 72,
                snapshot.isConnected ? literal("ONLINE", 6) : literal("OFFLINE", 7),
                snapshot.isConnected ? color::kSuccess : color::kWarning, 1);
            display.fillRect({14, 104, 292, 66}, color::kSurface);
            drawLabel(display, 24, 116, "PHOTO GALLERY", 13, color::kAccent);
            drawLabel(display, 24, 140, "Browse photos saved on microSD", 30, color::kText);
            break;
        case Screen::Gallery: {
            drawLabel(display, 18, 48, "SAVED ON MICROSD", 16, color::kAccent);
            if (snapshot.galleryCount == 0) {
                drawLabel(display, 18, 88, "No photos saved yet.", 20, color::kMuted);
                drawLabel(display, 18, 118, "New photos arrive from the web app.", 35);
            } else {
                char position[20] = {};
                const unsigned int current = snapshot.galleryIndex < snapshot.galleryCount
                    ? static_cast<unsigned int>(snapshot.galleryIndex + 1) : 1U;
                std::snprintf(position, sizeof(position), "%u / %u", current,
                    static_cast<unsigned int>(snapshot.galleryCount));
                drawLabel(display, 18, 82, "PHOTO", 5, color::kMuted);
                display.drawText(18, 108, literal(position,
                    static_cast<std::uint16_t>(std::strlen(position))), color::kText, 2);
                display.fillRect({14, 138, 136, 38}, color::kSurface);
                display.fillRect({170, 138, 136, 38}, color::kSurface);
                drawLabel(display, 34, 152, "PREVIOUS", 8, color::kText);
                drawLabel(display, 204, 152, "NEXT", 4, color::kText);
                drawLabel(display, 18, 181, "Touch an opened photo to return here.", 37, color::kMuted);
            }
            break;
        }
        default:
            drawLabel(display, 18, 54, "DEVICE HEALTH", 13, color::kAccent);
            drawLabel(display, 18, 88, "Connection", 10, color::kMuted);
            display.drawText(126, 88,
                snapshot.isConnected ? literal("ONLINE", 6) : literal("OFFLINE", 7),
                snapshot.isConnected ? color::kSuccess : color::kWarning, 1);
            break;
    }
}

void DeviceUiRenderer::render(const NavigationState& navigation,
                             const UiSnapshot& snapshot,
                             IDisplaySurface& display) const {
    display.beginFrame(color::kBackground);
    drawHeader(navigation.currentScreen(), snapshot, display);
    drawContent(navigation.currentScreen(), snapshot, display);
    drawNavigation(navigation.activeNavigationItem(), display);
    display.endFrame();
}

}  // namespace ui
}  // namespace smart_heart
