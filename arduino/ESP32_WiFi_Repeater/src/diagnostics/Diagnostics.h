#pragma once
#include <Arduino.h>

// Serial status and ESP32-only internet checks; these do not measure client speed.
namespace Diagnostics {
void resetInternetResult();
void update(uint32_t now, bool connected, unsigned generation);
}
