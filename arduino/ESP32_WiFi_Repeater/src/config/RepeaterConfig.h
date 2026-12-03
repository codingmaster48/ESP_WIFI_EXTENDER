#pragma once
#include <Arduino.h>

// Replace every SET_/CHANGE_ME placeholder before building or flashing.
namespace Config {
constexpr const char *ROUTER_SSID = "SET_ROUTER_SSID";
constexpr const char *ROUTER_PASSWORD = "CHANGE_ME_ROUTER_PASSWORD";
constexpr const char *HOTSPOT_SSID = "SET_HOTSPOT_SSID";
constexpr const char *HOTSPOT_PASSWORD = "CHANGE_ME_HOTSPOT_PASSWORD";
const bool HIDDEN_HOTSPOT = true;
const IPAddress AP_IP(192, 168, 50, 1);
const IPAddress AP_MASK(255, 255, 255, 0);
const IPAddress LEASE_START(192, 168, 50, 2);

constexpr uint32_t RETRY_MS = 10000;
constexpr uint32_t SHARING_RETRY_MS = 2000;
constexpr uint32_t STATUS_MS = 10000;
constexpr uint32_t INTERNET_TEST_MS = 30000;
constexpr const char *TEST_URL = "http://example.com";
} // namespace Config
