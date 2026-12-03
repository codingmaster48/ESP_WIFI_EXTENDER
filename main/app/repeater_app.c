#include "app/repeater_app.h"
#include "web/web_dashboard.h"
#include "settings/settings_store.h"
#include "devices/device_policy.h"
#include "app/repeater_context.h"
#include "config/repeater_config.h"
#include "storage/storage_init.h"
#include "wifi/wifi_manager.h"
#include "sharing/internet_sharing.h"
#include "diagnostics/network_status.h"
#include "diagnostics/connectivity_check.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "repeater_app";
static repeater_context_t context;

void repeater_app_run(void)
{
    storage_init();
    ESP_ERROR_CHECK(settings_init());
    ESP_ERROR_CHECK(device_policy_init());
    if (!repeater_context_init(&context)) {
        ESP_LOGE(TAG, "Cannot allocate state mutex");
        return;
    }
    repeater_context_t *ctx = &context;
    ESP_LOGI(TAG, "ESP32 Wi-Fi Repeater - Native ESP-IDF");
    wifi_manager_start(ctx);
    // A dashboard failure must not take down Wi-Fi internet sharing.
    esp_err_t web_error = settings_admin_init();
    if (web_error == ESP_OK) web_error = web_dashboard_start(ctx);
    if (web_error != ESP_OK) {
        ESP_LOGE(TAG, "Dashboard startup failed: %s", esp_err_to_name(web_error));
    }

    TickType_t last_status_print = 0;
    TickType_t last_internet_test = 0;

    while (1) {
        device_policy_poll();
        xSemaphoreTake(ctx->lock, portMAX_DELAY);
        TickType_t now = xTaskGetTickCount();
        wifi_manager_poll_locked(ctx, now);
        internet_sharing_update_locked(ctx);
        if (now - last_status_print >= pdMS_TO_TICKS(REPEATER_STATUS_INTERVAL_MS)) {
            last_status_print = now;
            network_status_print_locked(ctx);
        }
        bool run_test = ctx->sta_connected &&
                        now - last_internet_test >= pdMS_TO_TICKS(REPEATER_TEST_INTERVAL_MS);
        unsigned generation = ctx->connection_generation;
        xSemaphoreGive(ctx->lock);

        // Keep the blocking HTTP operation out of the event-loop state lock.
        if (run_test) {
            last_internet_test = now;
            bool ok = connectivity_check_run();
            xSemaphoreTake(ctx->lock, portMAX_DELAY);
            if (ctx->sta_connected && generation == ctx->connection_generation) {
                ctx->internet_verified = ok;
                ESP_LOGI(TAG, "ESP32 internet test: %s", ok ? "VERIFIED" : "FAILED");
            }
            xSemaphoreGive(ctx->lock);
        }
        vTaskDelay(pdMS_TO_TICKS(REPEATER_LOOP_INTERVAL_MS));
    }
}
