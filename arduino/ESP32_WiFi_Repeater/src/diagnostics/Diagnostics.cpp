#include "Diagnostics.h"
#include "../config/RepeaterConfig.h"
#include "../wifi/WifiConnection.h"
#include "../sharing/InternetSharing.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <esp_wifi.h>
#include <esp_mac.h>

namespace Diagnostics {
namespace {
bool internetVerified = false;
uint32_t lastStatus = 0, lastTest = 0;
void printStatus() {
  Serial.printf("\nRouter: %s, IP: %s, RSSI: %d dBm\n",
                WiFi.status() == WL_CONNECTED ? "connected" : "disconnected",
                WiFi.localIP().toString().c_str(), WiFi.RSSI());
  Serial.printf("AP: %s, IP: %s, clients: %u, channel: %d\n",
                Config::HOTSPOT_SSID, WiFi.softAPIP().toString().c_str(),
                WiFi.softAPgetStationNum(), WiFi.channel());
  Serial.printf("NAPT: %s, DNS: %s, ESP32 internet test: %s\n",
                InternetSharing::enabled() ? "ENABLED" : "DISABLED", InternetSharing::dns().toString().c_str(),
                internetVerified ? "VERIFIED" : "NOT VERIFIED");
  wifi_sta_list_t clients = {};
  if (esp_wifi_ap_get_sta_list(&clients) == ESP_OK) {
    for (int i = 0; i < clients.num; ++i) {
      Serial.printf("Client " MACSTR ": RSSI=%d dBm\n",
                    MAC2STR(clients.sta[i].mac), clients.sta[i].rssi);
    }
  }
}

} // private diagnostics state

void resetInternetResult() { internetVerified = false; }

void update(uint32_t now, bool connected, unsigned generation) {
  if (now - lastStatus >= Config::STATUS_MS) {
    lastStatus = now;
    printStatus();
  }
  if (connected && InternetSharing::enabled() && now - lastTest >= Config::INTERNET_TEST_MS) {
    lastTest = now;
    // This checks the ESP32 only. Validate browsing separately on a hotspot client.
    WiFiClient client;
    HTTPClient http;
    http.setConnectTimeout(3000);
    http.setTimeout(3000);
    int code = -1;
    if (http.begin(client, Config::TEST_URL)) code = http.GET();
    http.end();
    internetVerified = WifiConnection::generation() == generation &&
                       WifiConnection::connected() && code > 0 && code < 400;
  }
}
} // namespace Diagnostics
