#pragma once
#include <Arduino.h>

// Owns DHCP DNS, subnet validation and IPv4 network address translation (NAPT).
namespace InternetSharing {
bool configure();
bool disable();
bool enabled();
IPAddress dns();
}
