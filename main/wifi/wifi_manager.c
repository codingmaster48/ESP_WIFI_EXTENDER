#include "wifi/wifi_manager.h"
#include "settings/settings_store.h"
#include "devices/device_policy.h"
#include "config/repeater_config.h"
#include "sharing/internet_sharing.h"
#include <string.h>
#include "esp_wifi.h"
#include "esp_mac.h"
#include "esp_event.h"
#include "esp_log.h"

static const char *TAG = "wifi_manager";

static void request_connection(repeater_context_t *ctx)
{
    esp_err_t err = esp_wifi_connect();
    ctx->retry_pending = (err != ESP_OK);
    if (ctx->retry_pending) {
        ctx->retry_at = xTaskGetTickCount();
        ESP_LOGW(TAG, "Connect failed: %s; retry in 10 seconds", esp_err_to_name(err));
    }
}

static void event_handler(void* arg, esp_event_base_t event_base,
                          int32_t event_id, void* event_data)
{
    repeater_context_t *ctx = arg;
    xSemaphoreTake(ctx->lock, portMAX_DELAY);
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        request_connection(ctx);
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *event = event_data;
        ESP_LOGW(TAG, "Router disconnected: reason=%u, RSSI=%d dBm", event->reason, event->rssi);
        ctx->sta_connected = false;
        ctx->dns_ready = false;
        ctx->internet_verified = false;
        ++ctx->connection_generation;
        internet_sharing_disable_locked(ctx);
        if (ctx->retry_num < REPEATER_MAX_IMMEDIATE_RETRIES) {
            ++ctx->retry_num;
            request_connection(ctx);
        } else {
            ctx->retry_pending = true;
            ctx->retry_at = xTaskGetTickCount();
            ESP_LOGW(TAG, "Router unavailable; retrying in 10 seconds");
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "Router IP: " IPSTR, IP2STR(&event->ip_info.ip));
        internet_sharing_disable_locked(ctx);
        ctx->retry_num = 0;
        ctx->retry_pending = false;
        ctx->sta_connected = true;
        ctx->dns_ready = false;
        ctx->internet_verified = false;
        ++ctx->connection_generation;
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_LOST_IP) {
        ctx->sta_connected = false;
        ctx->dns_ready = false;
        ctx->internet_verified = false;
        ++ctx->connection_generation;
        internet_sharing_disable_locked(ctx);
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_START) {
        esp_err_t err = esp_netif_dhcps_start(ctx->ap_netif);
        if (err != ESP_OK && err != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED) {
            ESP_LOGE(TAG, "AP DHCP start failed: %s", esp_err_to_name(err));
        }
        ctx->ap_started = true;
        ESP_LOGI(TAG, "AP started: %s", settings_active()->ap_ssid);
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_STOP) {
        ctx->ap_started = false;
        ctx->dns_ready = false;
        internet_sharing_disable_locked(ctx);
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_STACONNECTED) {
        wifi_event_ap_staconnected_t *event = event_data;
        if (device_policy_blocked(event->mac)) {
            esp_wifi_deauth_sta(event->aid);
            ESP_LOGW(TAG, "Blocked client rejected: " MACSTR, MAC2STR(event->mac));
            xSemaphoreGive(ctx->lock);
            return;
        }
        ESP_LOGI(TAG, "Hotspot client joined: " MACSTR, MAC2STR(event->mac));
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_STADISCONNECTED) {
        wifi_event_ap_stadisconnected_t *event = event_data;
        ESP_LOGW(TAG, "Hotspot client left: " MACSTR ", reason=%u",
                 MAC2STR(event->mac), event->reason);
    }
    xSemaphoreGive(ctx->lock);
}

static void wifi_init_sta(repeater_context_t *ctx)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ctx->sta_netif = esp_netif_create_default_wifi_sta();
    ctx->ap_netif = esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &event_handler,
                                                        ctx,
                                                        &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &event_handler,
                                                        ctx,
                                                        &instance_got_ip));

    const repeater_settings_t *settings = settings_active();
    wifi_config_t wifi_config = {0};
    memcpy(wifi_config.sta.ssid, settings->router_ssid, strlen(settings->router_ssid));
    memcpy(wifi_config.sta.password, settings->router_password, strlen(settings->router_password));
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    // Our versioned NVS module owns credentials; avoid a second persistent Wi-Fi copy.
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));

    ESP_LOGI(TAG, "wifi_init_sta finished.");
}

static void wifi_init_ap(repeater_context_t *ctx)
{
    const repeater_settings_t *settings = settings_active();
    wifi_config_t wifi_config = {0};
    memcpy(wifi_config.ap.ssid, settings->ap_ssid, strlen(settings->ap_ssid));
    memcpy(wifi_config.ap.password, settings->ap_password, strlen(settings->ap_password));
    wifi_config.ap.ssid_len = strlen(settings->ap_ssid);
    wifi_config.ap.ssid_hidden = settings->hidden;
    wifi_config.ap.channel = settings->channel;
    wifi_config.ap.max_connection = settings->max_clients;
    wifi_config.ap.authmode = WIFI_AUTH_WPA2_PSK;

    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));

    esp_netif_ip_info_t ip_info;
    repeater_config_ap_ip(&ip_info);
    esp_err_t err = esp_netif_dhcps_stop(ctx->ap_netif);
    if (err != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) ESP_ERROR_CHECK(err);
    ESP_ERROR_CHECK(esp_netif_set_ip_info(ctx->ap_netif, &ip_info));
    // Our AP_START handler starts DHCP; upstream DNS is supplied after a router lease.
}

void wifi_manager_start(repeater_context_t *ctx)
{
    wifi_init_sta(ctx);
    wifi_init_ap(ctx);
    const repeater_settings_t *settings = settings_active();
    wifi_bandwidth_t bandwidth = settings->bandwidth == 40 ? WIFI_BW_HT40 : WIFI_BW_HT20;
    ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_STA, bandwidth));
    ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_AP, bandwidth));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(settings->power_save ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE));
    ESP_LOGI(TAG, "Radio: power saving %s, bandwidth %u MHz", settings->power_save ? "ON" : "OFF", settings->bandwidth);
}

void wifi_manager_poll_locked(repeater_context_t *ctx, TickType_t now)
{
    if (ctx->retry_pending && now - ctx->retry_at >= pdMS_TO_TICKS(REPEATER_RECONNECT_DELAY_MS)) {
        ctx->retry_num = 0;
        request_connection(ctx);
    }
}
