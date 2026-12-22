#include "smart_heart/cyd_hardware_adapter.hpp"

#ifdef ARDUINO_ARCH_ESP32

#include <algorithm>
#include <cstring>

namespace smart_heart {
namespace platform {

CydHardwareAdapter::CydHardwareAdapter()
    : spi_(HSPI),
      bus_(nullptr),
      display_(nullptr),
      touch_(kTouchCs, kTouchIrq),
      displayReady_(false),
      touchReady_(false) {}

CydHardwareAdapter::~CydHardwareAdapter() {
    delete display_;
    delete bus_;
}

bool CydHardwareAdapter::beginDisplay() {
    if (displayReady_) return true;

    // Candidate mapping from the exact ESP32-2432S024R R-profile research.
    // Do not call this until the physical board revision is confirmed.
    pinMode(kTftCs, OUTPUT);
    digitalWrite(kTftCs, HIGH);
    pinMode(kTouchCs, OUTPUT);
    digitalWrite(kTouchCs, HIGH);
    pinMode(kBacklight, OUTPUT);
    digitalWrite(kBacklight, LOW);

    spi_.begin(kTftSck, kTftMiso, kTftMosi, kTftCs);
    bus_ = new Arduino_HWSPI(
        kTftDc, kTftCs, kTftSck, kTftMosi, kTftMiso, &spi_, true);
    display_ = new Arduino_ILI9341(bus_, GFX_NOT_DEFINED, 1);

    if (bus_ == nullptr || display_ == nullptr || !display_->begin(kDisplaySpiHz)) {
        delete display_;
        delete bus_;
        display_ = nullptr;
        bus_ = nullptr;
        displayReady_ = false;
        return false;
    }

    display_->setRotation(1);
    digitalWrite(kBacklight, HIGH);
    displayReady_ = true;
    return true;
}

bool CydHardwareAdapter::beginTouch() {
    if (touchReady_) return true;
    if (!displayReady_) return false;

    touchReady_ = touch_.begin(spi_);
    if (touchReady_) {
        // The mapper owns calibration and axis transforms. Keep controller
        // samples raw so no unverified calibration is silently applied here.
        touch_.setRotation(0);
    }
    return touchReady_;
}

bool CydHardwareAdapter::readTouch(
    ui::RawTouchPoint& point, std::uint16_t& pressure) {
    if (!touchReady_) return false;

    const TS_Point sample = touch_.getPoint();
    // XPT2046 reports pressure as a signed 16-bit sample. Positive values
    // therefore fit directly in the public unsigned pressure representation.
    pressure = sample.z > 0 ? static_cast<std::uint16_t>(sample.z) : 0;
    if (pressure < kMinimumTouchPressure) return false;

    point.x = sample.x;
    point.y = sample.y;
    return true;
}

bool CydHardwareAdapter::displayReady() const {
    return displayReady_;
}

bool CydHardwareAdapter::touchReady() const {
    return touchReady_;
}

void CydHardwareAdapter::beginFrame(std::uint16_t background) {
    if (displayReady_) display_->fillScreen(background);
}

void CydHardwareAdapter::fillRect(
    const ui::Rect& rect, std::uint16_t tint) {
    if (!displayReady_ || !rect.isValid()) return;
    display_->fillRect(rect.x, rect.y, rect.width, rect.height, tint);
}

void CydHardwareAdapter::drawText(
    std::int16_t x, std::int16_t y, ui::TextSpan text,
    std::uint16_t tint, std::uint8_t scale) {
    if (!displayReady_ || text.data == nullptr || text.length == 0) return;

    // Arduino_GFX's built-in font is byte-oriented. Keep this adapter bounded
    // and allocation-free; UTF-8 shaping/Arabic glyph rendering is a separate
    // typography capability and is not implied by this primitive.
    char buffer[192] = {};
    const std::size_t count = std::min<std::size_t>(
        text.length, sizeof(buffer) - 1);
    std::memcpy(buffer, text.data, count);

    display_->setTextWrap(false);
    display_->setTextColor(tint);
    display_->setTextSize(scale == 0 ? 1 : scale);
    display_->setCursor(x, y);
    display_->print(buffer);
}

void CydHardwareAdapter::endFrame() {
    // Immediate-mode Arduino_GFX draws synchronously; no framebuffer flush.
}

}  // namespace platform
}  // namespace smart_heart

#endif  // ARDUINO_ARCH_ESP32
