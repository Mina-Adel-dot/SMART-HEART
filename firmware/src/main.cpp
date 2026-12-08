#include <Arduino.h>

namespace smart_heart {

void initialize() {
    Serial.begin(115200);
    delay(100);
    Serial.println();
    Serial.println("SMART HEART firmware booting");
    Serial.println("Board profile: generic ESP32; CYD peripherals not initialized");
}

void update() {
    // Keep the main loop non-blocking. Feature modules will be added here.
}

}  // namespace smart_heart

void setup() {
    smart_heart::initialize();
}

void loop() {
    smart_heart::update();
    yield();
}
