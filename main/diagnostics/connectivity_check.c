#include "diagnostics/connectivity_check.h"
#include "config/repeater_config.h"
#include "esp_http_client.h"

bool connectivity_check_run(void)
{
    esp_http_client_config_t config = {
        .url = REPEATER_TEST_URL,
        .timeout_ms = REPEATER_TEST_TIMEOUT_MS,
        .method = HTTP_METHOD_GET,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) return false;
    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    return (err == ESP_OK && status > 0 && status < 400);
}

