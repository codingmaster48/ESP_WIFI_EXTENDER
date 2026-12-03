#pragma once
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_netif.h"

// One application-owned instance, with lifetime extending through all Wi-Fi events.
// After startup, every field is accessed under lock by the app task/event loop.
// APIs ending in _locked require the caller to hold this mutex; they do not lock again.
typedef struct {
    SemaphoreHandle_t lock;
    esp_netif_t *sta_netif;
    esp_netif_t *ap_netif;
    bool retry_pending;
    TickType_t retry_at;
    int retry_num;
    unsigned connection_generation;
    bool sta_connected;
    bool ap_started;
    bool dns_ready;
    bool napt_enabled;
    bool internet_verified;
} repeater_context_t;

// Call once before registering events; returns false if mutex allocation fails.
bool repeater_context_init(repeater_context_t *ctx);
