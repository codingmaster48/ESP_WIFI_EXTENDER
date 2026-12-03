// Open this file in Arduino IDE. The module .cpp files under src/ compile automatically.
// Board: ESP32 Dev Module; esp32 by Espressif Systems 3.3.12.
#include "src/config/RepeaterConfig.h"
#include "src/wifi/WifiConnection.h"
#include "src/sharing/InternetSharing.h"
#include "src/diagnostics/Diagnostics.h"

namespace {
bool initialized = false;
unsigned handledGeneration = 0;
uint32_t lastSharingAttempt = 0;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("ESP32 hidden Wi-Fi repeater - Arduino");
  initialized = WifiConnection::begin();
}

void loop() {
  if (!initialized) { delay(1000); return; }
  const uint32_t now = millis();
  const unsigned generation = WifiConnection::generation();
  const bool connected = WifiConnection::connected();

  // Clear old connection state before configuring a new upstream connection.
  if (generation != handledGeneration || !connected) {
    Diagnostics::resetInternetResult();
    if (!InternetSharing::disable()) { delay(100); return; }
    handledGeneration = generation;
  }

  WifiConnection::retryIfNeeded(now);
  if (connected && !InternetSharing::enabled() &&
      now - lastSharingAttempt >= Config::SHARING_RETRY_MS) {
    lastSharingAttempt = now;
    InternetSharing::configure();
  }

  Diagnostics::update(now, connected, generation);
  delay(100);
}
