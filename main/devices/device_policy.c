#include "devices/device_policy.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_wifi.h"
#include "esp_timer.h"
#include "nvs.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

typedef struct { uint32_t version; uint32_t count; device_rule_t rules[DEVICE_RULE_LIMIT]; } rule_store_t;
static rule_store_t store = {.version = 1};
static SemaphoreHandle_t lock;
static uint8_t kick_mac[6];
static int64_t kick_at;

bool device_parse_mac(const char *text, uint8_t mac[6])
{
    if (!text || strlen(text) != 17) return false;
    unsigned bytes[6];
    for (int i = 0; i < 17; ++i) {
        if (i % 3 == 2) { if (text[i] != ':') return false; }
        else if (!isxdigit((unsigned char)text[i])) return false;
    }
    if (sscanf(text, "%2x:%2x:%2x:%2x:%2x:%2x", &bytes[0], &bytes[1], &bytes[2], &bytes[3], &bytes[4], &bytes[5]) != 6) return false;
    unsigned any = 0;
    for (int i = 0; i < 6; ++i) { mac[i] = bytes[i]; any |= bytes[i]; }
    return any && !(mac[0] & 1); // Exclude zero and multicast/broadcast addresses.
}

esp_err_t device_policy_init(void)
{
    lock = xSemaphoreCreateMutex();
    if (!lock) return ESP_ERR_NO_MEM;
    nvs_handle_t handle;
    esp_err_t err = nvs_open("relay_devices", NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    rule_store_t saved;
    size_t length = sizeof(saved);
    err = nvs_get_blob(handle, "rules", &saved, &length);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    if (length != sizeof(saved) || saved.version != 1 || saved.count > DEVICE_RULE_LIMIT) return ESP_ERR_INVALID_STATE;
    for (size_t i = 0; i < saved.count; ++i) {
        if (!memchr(saved.rules[i].name, 0, sizeof(saved.rules[i].name)) || saved.rules[i].blocked > 1) return ESP_ERR_INVALID_STATE;
    }
    store = saved;
    return ESP_OK;
}

bool device_policy_blocked(const uint8_t mac[6])
{
    bool blocked = false;
    xSemaphoreTake(lock, portMAX_DELAY);
    for (size_t i = 0; i < store.count; ++i) if (!memcmp(mac, store.rules[i].mac, 6)) blocked = store.rules[i].blocked;
    xSemaphoreGive(lock);
    return blocked;
}

size_t device_policy_snapshot(device_rule_t *out, size_t capacity)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    size_t count = store.count < capacity ? store.count : capacity;
    memcpy(out, store.rules, count * sizeof(*out));
    xSemaphoreGive(lock);
    return count;
}

static esp_err_t persist(const rule_store_t *candidate)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open("relay_devices", NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(handle, "rules", candidate, sizeof(*candidate));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}

esp_err_t device_policy_save(const uint8_t mac[6], const char *name, bool blocked)
{
    size_t length = strlen(name);
    if (length > 32) return ESP_ERR_INVALID_ARG;
    for (size_t i = 0; i < length; ++i) if ((unsigned char)name[i] < 32 || name[i] == 127) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    rule_store_t candidate = store;
    size_t slot = 0;
    while (slot < candidate.count && memcmp(mac, candidate.rules[slot].mac, 6)) ++slot;
    if (slot == DEVICE_RULE_LIMIT) { xSemaphoreGive(lock); return ESP_ERR_NO_MEM; }
    if (slot == candidate.count) ++candidate.count;
    memcpy(candidate.rules[slot].mac, mac, 6);
    snprintf(candidate.rules[slot].name, sizeof(candidate.rules[slot].name), "%s", name);
    candidate.rules[slot].blocked = blocked;
    esp_err_t err = persist(&candidate);
    if (err == ESP_OK) store = candidate;
    xSemaphoreGive(lock);
    return err;
}

esp_err_t device_policy_forget(const uint8_t mac[6])
{
    xSemaphoreTake(lock, portMAX_DELAY);
    rule_store_t candidate = store;
    size_t slot = 0;
    while (slot < candidate.count && memcmp(mac, candidate.rules[slot].mac, 6)) ++slot;
    if (slot == candidate.count) { xSemaphoreGive(lock); return ESP_ERR_NOT_FOUND; }
    memmove(&candidate.rules[slot], &candidate.rules[slot+1], (candidate.count-slot-1)*sizeof(device_rule_t));
    memset(&candidate.rules[--candidate.count], 0, sizeof(device_rule_t));
    esp_err_t err = persist(&candidate);
    if (err == ESP_OK) store = candidate;
    xSemaphoreGive(lock);
    return err;
}

esp_err_t device_policy_disconnect(const uint8_t mac[6])
{
    uint16_t aid;
    if (esp_wifi_ap_get_sta_aid(mac, &aid) != ESP_OK || !aid) return ESP_ERR_NOT_FOUND;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (kick_at) { xSemaphoreGive(lock); return ESP_ERR_INVALID_STATE; }
    memcpy(kick_mac, mac, 6);
    kick_at = esp_timer_get_time() + 1500000;
    xSemaphoreGive(lock);
    return ESP_OK;
}

void device_policy_poll(void)
{
    uint8_t pending[6];
    bool kick = false;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (kick_at && esp_timer_get_time() >= kick_at) {
        memcpy(pending, kick_mac, 6); kick_at = 0; kick = true;
    }
    xSemaphoreGive(lock);
    uint16_t aid;
    if (kick && esp_wifi_ap_get_sta_aid(pending, &aid) == ESP_OK && aid) esp_wifi_deauth_sta(aid);
    wifi_sta_list_t clients = {0};
    if (esp_wifi_ap_get_sta_list(&clients) != ESP_OK) return;
    for (int i = 0; i < clients.num; ++i) {
        if (device_policy_blocked(clients.sta[i].mac) &&
            esp_wifi_ap_get_sta_aid(clients.sta[i].mac, &aid) == ESP_OK && aid) esp_wifi_deauth_sta(aid);
    }
}
