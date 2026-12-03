#include "WifiConnection.h"
#include "../config/RepeaterConfig.h"
#include <WiFi.h>
#include <atomic>
#include <esp_wifi.h>
#include <esp_mac.h>

namespace WifiConnection {
using namespace Config;
namespace {
std::atomic<unsigned> connectionGeneration{0};
uint32_t lastRetry = 0;
void onWiFiEvent(arduino_event_id_t event, arduino_event_info_t info) {
  // Arduino calls this on another task. Network setup is owned by loop().
  switch (event) {
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
    case ARDUINO_EVENT_WIFI_STA_LOST_IP:
      ++connectionGeneration;
      break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
      ++connectionGeneration;
      Serial.printf("Router disconnected: reason=%u\n", info.wifi_sta_disconnected.reason);
      break;
    case ARDUINO_EVENT_WIFI_AP_STACONNECTED:
      Serial.printf("Hotspot client joined: " MACSTR "\n", MAC2STR(info.wifi_ap_staconnected.mac));
      break;
    case ARDUINO_EVENT_WIFI_AP_STADISCONNECTED:
      Serial.printf("Hotspot client left: " MACSTR ", reason=%u\n",
                    MAC2STR(info.wifi_ap_stadisconnected.mac), info.wifi_ap_stadisconnected.reason);
      break;
    default: break;
  }
}

} // private event state

bool begin() {
  WiFi.onEvent(onWiFiEvent);
  WiFi.setAutoReconnect(false); // loop retries indefinitely every 10 seconds.
  if (!WiFi.mode(WIFI_AP_STA) ||
      !WiFi.softAPConfig(AP_IP, AP_IP, AP_MASK, LEASE_START) ||
      !WiFi.softAP(HOTSPOT_SSID, HOTSPOT_PASSWORD, 1, HIDDEN_HOTSPOT, 4)) {
    Serial.println("AP setup failed. Check SSID/password and board selection.");
    return false;
  }
  if (!WiFi.AP.waitStatusBits(ESP_NETIF_STARTED_BIT, 5000)) {
    Serial.println("AP startup timed out.");
    return false;
  }
  if (esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20) != ESP_OK ||
      esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW_HT20) != ESP_OK || !WiFi.setSleep(false)) {
    Serial.println("Radio configuration failed.");
    return false;
  }
  WiFi.begin(ROUTER_SSID, ROUTER_PASSWORD);
  lastRetry = millis();
  Serial.println("Radio: power saving OFF, 20 MHz. Add the hidden network manually on your phone.");
  return true;
}


bool connected() {
  return WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0);
}

unsigned generation() { return connectionGeneration.load(); }

void retryIfNeeded(uint32_t now) {
  if (!connected() && now - lastRetry >= RETRY_MS) {
    lastRetry = now;
    Serial.println("Retrying router connection...");
    WiFi.reconnect();
  }
}
} // namespace WifiConnection
