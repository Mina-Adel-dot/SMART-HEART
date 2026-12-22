#pragma once

#include "smart_heart/device_ui_renderer.hpp"
#include "smart_heart/touch_coordinate_mapper.hpp"

#ifdef ARDUINO_ARCH_ESP32

#include <Arduino.h>
#include <SPI.h>
#include <Arduino_GFX_Library.h>
#include <XPT2046_Touchscreen.h>

namespace smart_heart {
namespace platform {

// Hardware adapter for the ESP32-2432S024R (R/resistive) candidate profile.
// This class is deliberately NOT constructed or initialized by main.cpp yet.
// Pin/controller confirmation and touch calibration remain final-board gates.
class CydHardwareAdapter final : public ui::IDisplaySurface {
public:
    CydHardwareAdapter();
    ~CydHardwareAdapter() override;

    CydHardwareAdapter(const CydHardwareAdapter&) = delete;
    CydHardwareAdapter& operator=(const CydHardwareAdapter&) = delete;

    bool beginDisplay();
    bool beginTouch();
    bool readTouch(ui::RawTouchPoint& point, std::uint16_t& pressure);

    bool displayReady() const;
    bool touchReady() const;

    void beginFrame(std::uint16_t background) override;
    void fillRect(const ui::Rect& rect, std::uint16_t color) override;
    void drawText(std::int16_t x, std::int16_t y, ui::TextSpan text,
                  std::uint16_t color, std::uint8_t scale) override;
    void endFrame() override;

private:
    static constexpr int kTftMosi = 13;
    static constexpr int kTftMiso = 12;
    static constexpr int kTftSck = 14;
    static constexpr int kTftCs = 15;
    static constexpr int kTftDc = 2;
    static constexpr int kBacklight = 27;
    static constexpr int kTouchCs = 33;
    static constexpr int kTouchIrq = 36;
    static constexpr std::uint32_t kDisplaySpiHz = 24000000;
    static constexpr std::uint16_t kMinimumTouchPressure = 300;

    SPIClass spi_;
    // Keep concrete pointer types so destruction invokes the correct
    // derived destructors; Arduino_DataBus has no virtual destructor.
    Arduino_HWSPI* bus_;
    Arduino_ILI9341* display_;
    XPT2046_Touchscreen touch_;
    bool displayReady_;
    bool touchReady_;
};

}  // namespace platform
}  // namespace smart_heart

#endif  // ARDUINO_ARCH_ESP32
