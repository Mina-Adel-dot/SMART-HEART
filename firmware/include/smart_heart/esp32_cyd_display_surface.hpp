#pragma once

#include "smart_heart/device_ui_renderer.hpp"
#include "smart_heart/touch_coordinate_mapper.hpp"

#include <XPT2046_Touchscreen.h>
#include <FS.h>

#include <Arduino_GFX_Library.h>
#include <SPI.h>

namespace smart_heart {
namespace platform {

// ILI9341 display surface for the ESP32-2432S024R R-revision candidate map.
// This adapter is initialized by the integrated firmware runtime. Keep the
// final display-enabled board upload gated on the release sequence and physical validation.
class Esp32CydDisplaySurface : public ui::IDisplaySurface {
public:
    Esp32CydDisplaySurface();
    Esp32CydDisplaySurface(const Esp32CydDisplaySurface&) = delete;
    Esp32CydDisplaySurface& operator=(const Esp32CydDisplaySurface&) = delete;

    bool begin();
    bool isReady() const;
    bool isTouchReady() const;
    bool readTouch(ui::RawTouchPoint& point, std::uint16_t& pressure);
    bool drawJpegFromFilesystem(fs::FS& filesystem, const char* path);

    void beginFrame(std::uint16_t background) override;
    void fillRect(const ui::Rect& rect, std::uint16_t color) override;
    void drawText(std::int16_t x, std::int16_t y, ui::TextSpan text,
                  std::uint16_t color, std::uint8_t scale) override;
    void endFrame() override;

private:
    SPIClass spi_;
    Arduino_HWSPI bus_;
    Arduino_ILI9341 display_;
    XPT2046_Touchscreen touch_;
    bool ready_;
    bool touchReady_;
};

}  // namespace platform
}  // namespace smart_heart
