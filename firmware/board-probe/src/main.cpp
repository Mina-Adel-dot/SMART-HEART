#include <Arduino.h>
#include <cstdint>
#include <SPI.h>
#include <Arduino_GFX_Library.h>
#include <XPT2046_Touchscreen.h>

// Candidate pin map for ESP32-2432S024R (resistive R revision).
// This diagnostic profile is intentionally separate from production firmware.
// Confirm the board marking before flashing; do not reuse on S024C/N or S028 boards.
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
constexpr std::uint16_t kBlack = 0x0000;
constexpr std::uint16_t kWhite = 0xFFFF;
constexpr std::uint16_t kRed = 0xF800;
constexpr std::uint16_t kGreen = 0x07E0;
constexpr std::uint16_t kBlue = 0x001F;
constexpr std::uint16_t kAmber = 0xFD20;
constexpr std::uint16_t kBackground = 0x1082;

SPIClass displayTouchSpi(HSPI);
Arduino_DataBus* displayBus = new Arduino_HWSPI(
    kTftDc, kTftCs, kTftSck, kTftMosi, kTftMiso,
    &displayTouchSpi, true);
Arduino_GFX* display = new Arduino_ILI9341(
    displayBus, GFX_NOT_DEFINED, 1);
XPT2046_Touchscreen touch(kTouchCs, kTouchIrq);

bool displayReady = false;
std::uint32_t lastTouchReportAtMs = 0;

void drawProbeScreen() {
    display->fillScreen(kBackground);
    display->fillRect(0, 0, 320, 36, 0x2104);
    display->setTextWrap(false);
    display->setTextColor(kWhite);
    display->setTextSize(2);
    display->setCursor(10, 10);
    display->print("SMART HEART");

    display->setTextSize(1);
    display->setTextColor(0xBDF7);
    display->setCursor(10, 46);
    display->print("ILI9341 / XPT2046 HARDWARE PROBE");

    display->drawRect(8, 62, 304, 112, kWhite);
    display->fillRect(16, 72, 88, 42, kRed);
    display->fillRect(116, 72, 88, 42, kGreen);
    display->fillRect(216, 72, 88, 42, kBlue);
    display->fillRect(16, 124, 138, 38, kAmber);
    display->fillRect(166, 124, 138, 38, kWhite);

    display->setTextColor(kWhite);
    display->setCursor(10, 188);
    display->print("Tap the panel: raw X/Y/pressure -> Serial");
    display->setCursor(10, 204);
    display->print("Touch calibration is NOT applied.");
    display->setCursor(10, 220);
    display->print("Diagnostic only - not product firmware.");
}

}  // namespace

void setup() {
    Serial.begin(115200);
    delay(250);
    Serial.println();
    Serial.println("SMART HEART - CYD display/touch diagnostic");
    Serial.println("Profile: ESP32-2432S024R candidate pin map");
    Serial.println("Display: ILI9341 on HSPI; touch: XPT2046 on shared HSPI");
    Serial.println("SD, Wi-Fi, RGB outputs and application storage are not initialized.");

    // Keep chip-selects inactive before either device initializes.
    pinMode(kTftCs, OUTPUT);
    digitalWrite(kTftCs, HIGH);
    pinMode(kTouchCs, OUTPUT);
    digitalWrite(kTouchCs, HIGH);
    pinMode(kBacklight, OUTPUT);
    digitalWrite(kBacklight, LOW);

    displayReady = display->begin(kDisplaySpiHz);
    if (!displayReady) {
        Serial.println("DISPLAY INIT: FAILED");
        Serial.println("Do not guess another pin map or controller; capture this log.");
        return;
    }

    display->setRotation(1);  // 320 x 240 landscape logical viewport
    digitalWrite(kBacklight, HIGH);
    drawProbeScreen();
    Serial.println("DISPLAY INIT: OK (ILI9341 driver accepted initialization)");

    if (!touch.begin(displayTouchSpi)) {
        Serial.println("TOUCH INIT: FAILED");
        return;
    }
    touch.setRotation(1);  // Preserve raw controller axes for calibration capture.
    Serial.println("TOUCH INIT: OK (XPT2046; raw coordinates are not calibrated)");
    Serial.println("Tap each corner and the center; record raw X, Y and pressure.");
}

void loop() {
    if (!displayReady) {
        delay(1000);
        return;
    }

    const TS_Point point = touch.getPoint();
    const std::uint32_t nowMs = millis();
    if (point.z > 300 && nowMs - lastTouchReportAtMs >= 100) {
        lastTouchReportAtMs = nowMs;
        Serial.print("TOUCH raw | X: ");
        Serial.print(point.x);
        Serial.print(" Y: ");
        Serial.print(point.y);
        Serial.print(" Pressure: ");
        Serial.println(point.z);
    }

    delay(5);
}
