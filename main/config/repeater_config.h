#pragma once
#include "esp_netif.h"

// Replace every SET_/CHANGE_ME placeholder before building or flashing.
// Use Restore network defaults in Settings to reapply these values.
// Dashboard editing password (8-63 printable ASCII characters, no spaces).
// This compiled password overrides the older generated NVS admin key.
#define REPEATER_ADMIN_PASSWORD "CHANGE_ME_ADMIN_PASSWORD"

#define REPEATER_ROUTER_SSID      "SET_ROUTER_SSID"
#define REPEATER_ROUTER_PASSWORD      "CHANGE_ME_ROUTER_PASSWORD"
#define REPEATER_MAX_IMMEDIATE_RETRIES  5

#define REPEATER_AP_SSID        "SET_HOTSPOT_SSID"
#define REPEATER_AP_PASSWORD        "CHANGE_ME_HOTSPOT_PASSWORD"
#define REPEATER_AP_CHANNEL     1
#define REPEATER_MAX_CLIENTS       4

#define REPEATER_RECONNECT_DELAY_MS 10000

#define REPEATER_TEST_URL "http://example.com"
#define REPEATER_TEST_TIMEOUT_MS 5000

#define REPEATER_AP_HIDDEN 1
#define REPEATER_AP_ADDRESS {192, 168, 50, 1}
#define REPEATER_AP_NETMASK {255, 255, 255, 0}
#define REPEATER_STATUS_INTERVAL_MS 10000
#define REPEATER_TEST_INTERVAL_MS 30000
#define REPEATER_LOOP_INTERVAL_MS 1000

void repeater_config_ap_ip(esp_netif_ip_info_t *info);
