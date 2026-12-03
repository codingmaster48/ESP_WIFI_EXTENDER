#pragma once
#include <stdbool.h>

// Blocking HTTP check of the ESP32's own internet access (not hotspot clients).
// Never call while holding the application state mutex or from a Wi-Fi callback.
bool connectivity_check_run(void);
