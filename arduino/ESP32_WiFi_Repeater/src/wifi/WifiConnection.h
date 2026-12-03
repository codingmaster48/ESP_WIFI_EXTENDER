#pragma once
#include <Arduino.h>

// Owns Wi-Fi startup, event handling and router reconnection.
namespace WifiConnection {
bool begin();
bool connected();
unsigned generation(); // Changes whenever the upstream connection changes.
void retryIfNeeded(uint32_t now);
}
