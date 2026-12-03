#include "diagnostics/network_status.h"
#include "settings/settings_store.h"
#include "config/repeater_config.h"
#include "esp_wifi.h"
#include "esp_mac.h"
#include "esp_log.h"

static const char *TAG = "network_status";

void network_status_print_locked(const repeater_context_t *ctx)
{
    ESP_LOGI(TAG, "=== Network Status ===");
    if (ctx->sta_connected) {
        esp_netif_ip_info_t sta_ip = {0};
        esp_netif_get_ip_info(ctx->sta_netif, &sta_ip);
        wifi_ap_record_t ap_info = {0};
        esp_wifi_sta_get_ap_info(&ap_info);
        ESP_LOGI(TAG, "STA: Connected to %s", settings_active()->router_ssid);
        ESP_LOGI(TAG, "STA IP: " IPSTR, IP2STR(&sta_ip.ip));
        ESP_LOGI(TAG, "STA GW: " IPSTR, IP2STR(&sta_ip.gw));
        ESP_LOGI(TAG, "STA Mask: " IPSTR, IP2STR(&sta_ip.netmask));
        ESP_LOGI(TAG, "STA Channel: %d, RSSI: %d dBm", ap_info.primary, ap_info.rssi);
    } else {
        ESP_LOGI(TAG, "STA: Disconnected");
    }

    if (ctx->ap_started) {
        esp_netif_ip_info_t ap_ip = {0};
        esp_netif_get_ip_info(ctx->ap_netif, &ap_ip);
        ESP_LOGI(TAG, "AP SSID: %s", settings_active()->ap_ssid);
        ESP_LOGI(TAG, "AP IP: " IPSTR, IP2STR(&ap_ip.ip));
        ESP_LOGI(TAG, "AP Mask: " IPSTR, IP2STR(&ap_ip.netmask));
        uint8_t channel = 0;
        wifi_second_chan_t secondary;
        if (esp_wifi_get_channel(&channel, &secondary) == ESP_OK) {
            ESP_LOGI(TAG, "AP Channel: %u", channel);
        }
        wifi_sta_list_t sta_list = {0};
        esp_wifi_ap_get_sta_list(&sta_list);
        ESP_LOGI(TAG, "AP Clients: %d", sta_list.num);
        for (int i = 0; i < sta_list.num; ++i) {
            ESP_LOGI(TAG, "Client " MACSTR ": RSSI=%d dBm",
                     MAC2STR(sta_list.sta[i].mac), sta_list.sta[i].rssi);
        }
        esp_netif_dns_info_t dns = {0};
        if (ctx->dns_ready && esp_netif_get_dns_info(ctx->ap_netif, ESP_NETIF_DNS_MAIN, &dns) == ESP_OK) {
            ESP_LOGI(TAG, "AP advertised DNS: " IPSTR, IP2STR(&dns.ip.u_addr.ip4));
        }
    }
    ESP_LOGI(TAG, "NAPT: %s", ctx->napt_enabled ? "ENABLED" : "DISABLED");
    ESP_LOGI(TAG, "Internet sharing: %s", ctx->napt_enabled ? "ENABLED" : "NOT ENABLED");
    ESP_LOGI(TAG, "ESP32 internet test: %s", ctx->internet_verified ? "VERIFIED" : "NOT VERIFIED");
    ESP_LOGI(TAG, "=====================");
}

