#include "smart_heart/esp32_cyd_display_surface.hpp"

#include <Arduino.h>

#include <string>

namespace smart_heart {
namespace platform {
namespace {

constexpr int kTftMosi = 13;
constexpr int kTftMiso = 12;
constexpr int kTftSck = 14;
constexpr int kTftCs = 15;
constexpr int kTftDc = 2;
constexpr int kBacklight = 27;
constexpr int kTouchCs = 33;
constexpr std::uint32_t kDisplaySpiHz = 24000000;
constexpr std::size_t kMaximumTextSpanBytes = 256;

}  // namespace

Esp32CydDisplaySurface::Esp32CydDisplaySurface()
    : spi_(HSPI),
      bus_(new Arduino_HWSPI(
          kTftDc, kTftCs, kTftSck, kTftMosi, kTftMiso, &spi_, true)),
      display_(new Arduino_ILI9341(bus_, GFX_NOT_DEFINED, 1)),
      ready_(false) {}

Esp32CydDisplaySurface::~Esp32CydDisplaySurface() {
    delete display_;
    delete bus_;
}

bool Esp32CydDisplaySurface::begin() {
    if (ready_) return true;

    // Keep both shared-HSPI chip selects inactive during display startup.
    pinMode(kTftCs, OUTPUT);
    digitalWrite(kTftCs, HIGH);
    pinMode(kTouchCs, OUTPUT);
    digitalWrite(kTouchCs, HIGH);
    pinMode(kBacklight, OUTPUT);
    digitalWrite(kBacklight, LOW);

    if (!display_->begin(kDisplaySpiHz)) {
        return false;
    }

    display_->setRotation(1);  // 320 x 240 landscape viewport.
    display_->setTextWrap(false);
    digitalWrite(kBacklight, HIGH);
    ready_ = true;
    return true;
}

bool Esp32CydDisplaySurface::isReady() const {
    return ready_;
}

void Esp32CydDisplaySurface::beginFrame(std::uint16_t background) {
    if (ready_) display_->fillScreen(background);
}

void Esp32CydDisplaySurface::fillRect(
    const ui::Rect& rect, std::uint16_t color) {
    if (!ready_ || !rect.isValid()) return;
    display_->fillRect(rect.x, rect.y, rect.width, rect.height, color);
}

void Esp32CydDisplaySurface::drawText(
    std::int16_t x, std::int16_t y, ui::TextSpan text,
    std::uint16_t color, std::uint8_t scale) {
    if (!ready_ || text.data == nullptr || text.length == 0 ||
        text.length > kMaximumTextSpanBytes) return;

    // TextSpan is length-delimited, not guaranteed to be NUL terminated.
    // Copy only the bounded span before passing it to Arduino_GFX::print.
    const std::string bounded(text.data, text.length);
    display_->setTextColor(color);
    display_->setTextSize(scale == 0 ? 1 : scale);
    display_->setCursor(x, y);
    display_->print(bounded.c_str());
}

void Esp32CydDisplaySurface::endFrame() {
    // Arduino_GFX writes directly to the panel; no framebuffer flush is needed.
}

}  // namespace platform
}  // namespace smart_heart
