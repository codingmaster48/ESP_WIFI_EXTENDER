#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

// Versioned NVS settings. Active settings are immutable until the next restart.
typedef struct {
    uint32_t version;
    char router_ssid[33];
    char router_password[64];
    char ap_ssid[33];
    char ap_password[64];
    uint8_t hidden;
    uint8_t max_clients;
    uint8_t channel;
    uint8_t bandwidth;
    uint8_t power_save;
    uint8_t sharing;
} repeater_settings_t;

esp_err_t settings_init(void);
// Validate the compiled admin password before exposing HTTP edit endpoints.
esp_err_t settings_admin_init(void);
const repeater_settings_t *settings_active(void);
void settings_defaults(repeater_settings_t *out);
const char *settings_validate(const repeater_settings_t *value);
esp_err_t settings_save(const repeater_settings_t *value);
bool settings_admin_password_matches(const char *password);
