#include "smart_heart/esp32_cyd_display_surface.hpp"

#include <Arduino.h>

#include <TJpg_Decoder.h>

#include <cstring>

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
constexpr int kTouchIrq = 36;
constexpr std::uint32_t kDisplaySpiHz = 24000000;
constexpr std::size_t kMaximumTextSpanBytes = 256;
constexpr std::uint16_t kViewportWidth = 320;
constexpr std::uint16_t kViewportHeight = 240;
Arduino_ILI9341* jpegDisplayTarget = nullptr;

bool jpegTileOutput(int16_t x, int16_t y, uint16_t width,
                    uint16_t height, uint16_t* bitmap) {
    if (jpegDisplayTarget == nullptr || bitmap == nullptr) return false;
    jpegDisplayTarget->draw16bitRGBBitmap(x, y, bitmap, width, height);
    return true;
}

}  // namespace

Esp32CydDisplaySurface::Esp32CydDisplaySurface()
    : spi_(HSPI),
      bus_(kTftDc, kTftCs, kTftSck, kTftMosi, kTftMiso, &spi_, true),
      display_(&bus_, GFX_NOT_DEFINED, 1),
      touch_(kTouchCs, kTouchIrq),
      ready_(false),
      touchReady_(false) {}

bool Esp32CydDisplaySurface::begin() {
    if (ready_) return true;

    // Keep both shared-HSPI chip selects inactive during display startup.
    pinMode(kTftCs, OUTPUT);
    digitalWrite(kTftCs, HIGH);
    pinMode(kTouchCs, OUTPUT);
    digitalWrite(kTouchCs, HIGH);
    pinMode(kBacklight, OUTPUT);
    digitalWrite(kBacklight, LOW);

    if (!display_.begin(kDisplaySpiHz)) {
        return false;
    }

    display_.setRotation(1);  // 320 x 240 landscape viewport.
    display_.setTextWrap(false);
    digitalWrite(kBacklight, HIGH);
    ready_ = true;
    touchReady_ = touch_.begin(spi_);
    if (touchReady_) touch_.setRotation(1);
    return true;
}

bool Esp32CydDisplaySurface::isReady() const {
    return ready_;
}

bool Esp32CydDisplaySurface::isTouchReady() const {
    return touchReady_;
}

bool Esp32CydDisplaySurface::readTouch(
    ui::RawTouchPoint& point, std::uint16_t& pressure) {
    if (!touchReady_) return false;
    const TS_Point sample = touch_.getPoint();
    pressure = sample.z > 0 ? static_cast<std::uint16_t>(sample.z) : 0;
    if (sample.z <= 300) return false;
    point.x = sample.x;
    point.y = sample.y;
    return true;
}

bool Esp32CydDisplaySurface::drawJpegFromFilesystem(
    fs::FS& filesystem, const char* path) {
    if (!ready_ || path == nullptr || path[0] != '/') return false;

    std::uint16_t sourceWidth = 0;
    std::uint16_t sourceHeight = 0;
    if (TJpgDec.getFsJpgSize(&sourceWidth, &sourceHeight, path, filesystem) != JDR_OK ||
        sourceWidth == 0 || sourceHeight == 0 ||
        sourceWidth > 4096 || sourceHeight > 4096) return false;

    std::uint8_t scale = 1;
    while (((sourceWidth + scale - 1) / scale) > kViewportWidth ||
           ((sourceHeight + scale - 1) / scale) > kViewportHeight) {
        scale = static_cast<std::uint8_t>(scale * 2);
        if (scale > 8) return false;
    }

    const std::uint16_t renderedWidth =
        static_cast<std::uint16_t>((sourceWidth + scale - 1) / scale);
    const std::uint16_t renderedHeight =
        static_cast<std::uint16_t>((sourceHeight + scale - 1) / scale);
    const std::int16_t x = static_cast<std::int16_t>((kViewportWidth - renderedWidth) / 2);
    const std::int16_t y = static_cast<std::int16_t>((kViewportHeight - renderedHeight) / 2);

    TJpgDec.setJpgScale(scale);
    TJpgDec.setCallback(jpegTileOutput);
    jpegDisplayTarget = &display_;
    display_.fillScreen(0x0000);
    const JRESULT result = TJpgDec.drawFsJpg(x, y, path, filesystem);
    jpegDisplayTarget = nullptr;
    return result == JDR_OK;
}


void Esp32CydDisplaySurface::beginFrame(std::uint16_t background) {
    if (ready_) display_.fillScreen(background);
}

void Esp32CydDisplaySurface::fillRect(
    const ui::Rect& rect, std::uint16_t color) {
    if (!ready_ || !rect.isValid()) return;
    display_.fillRect(rect.x, rect.y, rect.width, rect.height, color);
}

void Esp32CydDisplaySurface::drawText(
    std::int16_t x, std::int16_t y, ui::TextSpan text,
    std::uint16_t color, std::uint8_t scale) {
    if (!ready_ || text.data == nullptr || text.length == 0 ||
        text.length > kMaximumTextSpanBytes) return;

    // TextSpan is length-delimited, not guaranteed to be NUL terminated.
    // Use a fixed bounded buffer to avoid heap allocation during each frame.
    char bounded[kMaximumTextSpanBytes + 1] = {};
    std::memcpy(bounded, text.data, text.length);
    display_.setTextColor(color);
    display_.setTextSize(scale == 0 ? 1 : scale);
    display_.setCursor(x, y);
    display_.print(bounded);
}

void Esp32CydDisplaySurface::endFrame() {
    // Arduino_GFX writes directly to the panel; no framebuffer flush is needed.
}

}  // namespace platform
}  // namespace smart_heart
