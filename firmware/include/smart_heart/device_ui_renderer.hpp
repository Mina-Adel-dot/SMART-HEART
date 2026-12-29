#pragma once

#include "smart_heart/device_ui.hpp"

#include <cstdint>

namespace smart_heart {
namespace ui {

struct TextSpan {
    const char* data = nullptr;
    std::uint16_t length = 0;
};

constexpr std::uint8_t kInboxPreviewCount = 3;

struct UiSnapshot {
    TextSpan clockText;
    TextSpan connectionText;
    TextSpan latestMessage;
    TextSpan quickActionLabels[5];
    TextSpan inboxSenders[kInboxPreviewCount];
    TextSpan inboxContents[kInboxPreviewCount];
    TextSpan inboxDates[kInboxPreviewCount];
    bool inboxUnread[kInboxPreviewCount] = {};
    std::uint8_t inboxCount = 0;
    std::uint16_t unreadCount = 0;
    std::uint16_t galleryCount = 0;
    std::uint16_t galleryIndex = 0;
    std::uint8_t brightnessPercent = 65;
    bool hasLatestMessage = false;
    bool isConnected = false;
};

namespace color {
constexpr std::uint16_t kBackground = 0x1082;
constexpr std::uint16_t kSurface = 0x2104;
constexpr std::uint16_t kSurfaceRaised = 0x3186;
constexpr std::uint16_t kText = 0xFFFF;
constexpr std::uint16_t kMuted = 0xBDF7;
constexpr std::uint16_t kAccent = 0xF1B2;
constexpr std::uint16_t kSuccess = 0x07E0;
constexpr std::uint16_t kWarning = 0xFD20;
constexpr std::uint16_t kTrack = 0x528A;
}  // namespace color

// Hardware adapters implement these small primitives using the selected TFT
// library. The core never assumes a controller, pinout, framebuffer, or font.
class IDisplaySurface {
public:
    virtual ~IDisplaySurface() {}
    virtual void beginFrame(std::uint16_t background) = 0;
    virtual void fillRect(const Rect& rect, std::uint16_t color) = 0;
    virtual void drawText(std::int16_t x, std::int16_t y, TextSpan text,
                          std::uint16_t color, std::uint8_t scale) = 0;
    virtual void endFrame() = 0;
};

class DeviceUiRenderer {
public:
    void render(const NavigationState& navigation,
                const UiSnapshot& snapshot,
                IDisplaySurface& display) const;

private:
    static TextSpan screenTitle(Screen screen);
    static void drawHeader(Screen screen, const UiSnapshot& snapshot,
                           IDisplaySurface& display);
    static void drawNavigation(NavigationItem active,
                               IDisplaySurface& display);
    static void drawContent(Screen screen, const UiSnapshot& snapshot,
                            IDisplaySurface& display);
};

}  // namespace ui
}  // namespace smart_heart
