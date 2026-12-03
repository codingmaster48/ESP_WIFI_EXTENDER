#include "settings/settings_store.h"
#include "config/repeater_config.h"
#include "nvs.h"
#include "esp_log.h"
#include <stdio.h>
#include <string.h>

#define SETTINGS_VERSION 1
static repeater_settings_t active;
static const char admin_password[] = REPEATER_ADMIN_PASSWORD;
_Static_assert(sizeof(admin_password) >= 9 && sizeof(admin_password) <= 64,
               "Admin password must contain 8-63 characters");

void settings_defaults(repeater_settings_t *out)
{
    memset(out, 0, sizeof(*out));
    out->version = SETTINGS_VERSION;
    snprintf(out->router_ssid, sizeof(out->router_ssid), "%s", REPEATER_ROUTER_SSID);
    snprintf(out->router_password, sizeof(out->router_password), "%s", REPEATER_ROUTER_PASSWORD);
    snprintf(out->ap_ssid, sizeof(out->ap_ssid), "%s", REPEATER_AP_SSID);
    snprintf(out->ap_password, sizeof(out->ap_password), "%s", REPEATER_AP_PASSWORD);
    out->hidden = REPEATER_AP_HIDDEN;
    out->max_clients = REPEATER_MAX_CLIENTS;
    out->channel = REPEATER_AP_CHANNEL;
    out->bandwidth = 20;
    out->sharing = 1;
}

static bool clean_text(const char *value, size_t capacity, size_t minimum)
{
    size_t length = strnlen(value, capacity);
    if (length < minimum || length >= capacity) return false;
    for (size_t i = 0; i < length; ++i) if ((unsigned char)value[i] < 32 || value[i] == 127) return false;
    return true;
}

const char *settings_validate(const repeater_settings_t *value)
{
    if (value->version != SETTINGS_VERSION) return "Unsupported settings version";
    if (!clean_text(value->router_ssid, sizeof(value->router_ssid), 1)) return "Router SSID must be 1-32 bytes without control characters";
    if (!clean_text(value->ap_ssid, sizeof(value->ap_ssid), 1)) return "Hotspot SSID must be 1-32 bytes without control characters";
    if (!clean_text(value->router_password, sizeof(value->router_password), 8)) return "Router WPA2 password must be 8-63 bytes";
    if (!clean_text(value->ap_password, sizeof(value->ap_password), 8)) return "Hotspot WPA2 password must be 8-63 bytes";
    if (value->hidden > 1 || value->power_save > 1 || value->sharing > 1) return "Invalid boolean setting";
    if (value->max_clients < 1 || value->max_clients > 10) return "Client limit must be between 1 and 10";
    if (value->channel < 1 || value->channel > 11) return "Fallback channel must be between 1 and 11";
    if (value->bandwidth != 20 && value->bandwidth != 40) return "Bandwidth must be 20 or 40 MHz";
    return NULL;
}

esp_err_t settings_save(const repeater_settings_t *value)
{
    if (settings_validate(value)) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;
    esp_err_t err = nvs_open("relay_config", NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(handle, "network", value, sizeof(*value));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}

esp_err_t settings_init(void)
{
    settings_defaults(&active);
    nvs_handle_t handle;
    esp_err_t err = nvs_open("relay_config", NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    repeater_settings_t saved;
    size_t length = sizeof(saved);
    err = nvs_get_blob(handle, "network", &saved, &length);
    if (err == ESP_OK && length == sizeof(saved) && !settings_validate(&saved)) active = saved;
    else if (err != ESP_ERR_NVS_NOT_FOUND) ESP_LOGW("settings", "Saved network settings invalid; using compiled defaults");
    nvs_close(handle);
    return ESP_OK;
}

esp_err_t settings_admin_init(void)
{
    // Deliberately use the configured password even on boards with an old NVS key.
    // No erase or migration of Wi-Fi settings or device rules is necessary.
    for (size_t i = 0; i < sizeof(admin_password) - 1; ++i) {
        if ((unsigned char)admin_password[i] < 33 || (unsigned char)admin_password[i] > 126)
            return ESP_ERR_INVALID_ARG;
    }
    ESP_LOGI("settings", "Dashboard editing password configured");
    return ESP_OK;
}

const repeater_settings_t *settings_active(void) { return &active; }

bool settings_admin_password_matches(const char *password)
{
    const size_t length = sizeof(admin_password) - 1;
    if (!password || strlen(password) != length) return false;
    unsigned difference = 0;
    for (size_t i = 0; i < length; ++i)
        difference |= (unsigned char)password[i] ^ (unsigned char)admin_password[i];
    return difference == 0;
}
