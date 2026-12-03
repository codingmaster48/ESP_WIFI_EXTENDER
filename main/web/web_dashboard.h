#pragma once
#include "app/repeater_context.h"
#include "esp_err.h"

// Start once after Wi-Fi initialization. ctx must live for the server lifetime.
// Public read-only status; management endpoints require the configured admin password.
// Wi-Fi passwords and the admin password are never returned over HTTP.
esp_err_t web_dashboard_start(repeater_context_t *ctx);
