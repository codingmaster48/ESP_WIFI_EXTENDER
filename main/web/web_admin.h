#pragma once
#include "esp_http_server.h"

// Registers authenticated settings, client-policy and system-action endpoints.
esp_err_t web_admin_register(httpd_handle_t server);
