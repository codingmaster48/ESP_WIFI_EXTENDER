#include "web/web_admin.h"
#include "settings/settings_store.h"
#include "devices/device_policy.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_mac.h"
#include "esp_log.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static esp_timer_handle_t restart_timer;
static bool restart_pending;

static esp_err_t json_send(httpd_req_t *req, cJSON *json, const char *status)
{
    if (!json) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Out of memory");
    char *body = cJSON_PrintUnformatted(json);
    cJSON_Delete(json);
    if (!body) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Out of memory");
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
    esp_err_t err = httpd_resp_send(req, body, HTTPD_RESP_USE_STRLEN);
    free(body);
    return err;
}

static esp_err_t message(httpd_req_t *req, const char *status, const char *text)
{
    cJSON *json = cJSON_CreateObject();
    if (json) cJSON_AddStringToObject(json, "message", text);
    return json_send(req, json, status);
}

static bool authorize(httpd_req_t *req)
{
    char key[64];
    size_t key_length = httpd_req_get_hdr_value_len(req, "X-Relay-Key");
    if (key_length < 8 || key_length > 63 ||
        httpd_req_get_hdr_value_str(req, "X-Relay-Key", key, sizeof(key)) != ESP_OK ||
        !settings_admin_password_matches(key)) {
        message(req, "401 Unauthorized", "Enter the dashboard admin password to unlock editing.");
        return false;
    }
    // No CORS. Cross-origin forms cannot attach the required custom key header.
    if (httpd_req_get_hdr_value_len(req, "Origin")) {
        char origin[128], host[96], expected[104];
        if (httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof(origin)) != ESP_OK ||
            httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) != ESP_OK) {
            message(req, "403 Forbidden", "Invalid request origin"); return false;
        }
        snprintf(expected, sizeof(expected), "http://%s", host);
        if (strcmp(origin, expected)) { message(req, "403 Forbidden", "Cross-origin edits are not allowed"); return false; }
    }
    return true;
}

static cJSON *read_json(httpd_req_t *req)
{
    char type[64];
    if (httpd_req_get_hdr_value_str(req, "Content-Type", type, sizeof(type)) != ESP_OK ||
        strncmp(type, "application/json", 16) || (type[16] && type[16] != ';')) {
        message(req, "415 Unsupported Media Type", "Send application/json"); return NULL;
    }
    if (req->content_len < 2 || req->content_len > 1536) {
        message(req, "413 Payload Too Large", "JSON body must be between 2 and 1536 bytes"); return NULL;
    }
    char body[1537];
    size_t received = 0;
    while (received < req->content_len) {
        int count = httpd_req_recv(req, body + received, req->content_len - received);
        if (count <= 0) { message(req, "408 Request Timeout", "Incomplete request"); return NULL; }
        received += count;
    }
    body[received] = 0;
    if (strlen(body) != received || strstr(body, "\\u0000")) {
        message(req, "400 Bad Request", "NUL characters are not accepted"); return NULL;
    }
    // All edit endpoints accept flat objects only; reject deep JSON before parsing.
    bool quoted = false, escaped = false;
    unsigned depth = 0;
    for (size_t i = 0; i < received; ++i) {
        char ch = body[i];
        if (quoted) {
            if (escaped) escaped = false;
            else if (ch == '\\') escaped = true;
            else if (ch == '"') quoted = false;
        } else if (ch == '"') quoted = true;
        else if (ch == '[' || (ch == '{' && ++depth > 1)) {
            message(req, "400 Bad Request", "Only a flat JSON object is accepted"); return NULL;
        } else if (ch == '}' && depth) --depth;
    }
    cJSON *json = cJSON_ParseWithLengthOpts(body, received + 1, NULL, true);
    if (!cJSON_IsObject(json)) { cJSON_Delete(json); message(req, "400 Bad Request", "Expected a JSON object"); return NULL; }
    for (cJSON *a = json->child; a; a = a->next) {
        for (cJSON *b = a->next; b; b = b->next) {
            if (!strcmp(a->string, b->string)) { cJSON_Delete(json); message(req, "400 Bad Request", "Duplicate field"); return NULL; }
        }
    }
    return json;
}

static bool field_text(cJSON *json, const char *key, char *out, size_t capacity, bool keep_empty)
{
    cJSON *value = cJSON_GetObjectItemCaseSensitive(json, key);
    if (!cJSON_IsString(value) || strlen(value->valuestring) >= capacity) return false;
    if (!keep_empty || value->valuestring[0]) snprintf(out, capacity, "%s", value->valuestring);
    return true;
}

static bool field_bool(cJSON *json, const char *key, uint8_t *out)
{
    cJSON *value = cJSON_GetObjectItemCaseSensitive(json, key);
    if (!cJSON_IsBool(value)) return false;
    *out = cJSON_IsTrue(value); return true;
}

static bool field_integer(cJSON *json, const char *key, uint8_t *out)
{
    cJSON *value = cJSON_GetObjectItemCaseSensitive(json, key);
    if (!cJSON_IsNumber(value) || value->valuedouble < 0 || value->valuedouble > 255 ||
        value->valuedouble != value->valueint) return false;
    *out = value->valueint; return true;
}

static cJSON *settings_json(void)
{
    const repeater_settings_t *s = settings_active();
    cJSON *json = cJSON_CreateObject();
    if (!json) return NULL;
    cJSON_AddStringToObject(json, "router_ssid", s->router_ssid);
    cJSON_AddStringToObject(json, "ap_ssid", s->ap_ssid);
    cJSON_AddBoolToObject(json, "hidden", s->hidden);
    cJSON_AddBoolToObject(json, "sharing", s->sharing);
    cJSON_AddBoolToObject(json, "power_save", s->power_save);
    cJSON_AddNumberToObject(json, "max_clients", s->max_clients);
    cJSON_AddNumberToObject(json, "channel", s->channel);
    cJSON_AddNumberToObject(json, "bandwidth", s->bandwidth);
    cJSON_AddBoolToObject(json, "restart_pending", restart_pending);
    return json;
}

static esp_err_t settings_get(httpd_req_t *req)
{
    if (!authorize(req)) return ESP_OK;
    return json_send(req, settings_json(), "200 OK");
}

static void restart_callback(void *arg) { esp_restart(); }

static esp_err_t restart_response(httpd_req_t *req)
{
    restart_pending = true;
    esp_err_t err = message(req, "202 Accepted", "Saved. Restarting in 3 seconds. Reconnect using the new hotspot details.");
    ESP_ERROR_CHECK(esp_timer_start_once(restart_timer, 3000000));
    return err;
}

static esp_err_t settings_post(httpd_req_t *req)
{
    if (!authorize(req)) return ESP_OK;
    if (restart_pending) return message(req, "409 Conflict", "A restart is already pending");
    cJSON *json = read_json(req);
    if (!json) return ESP_OK;
    repeater_settings_t candidate = *settings_active();
    bool valid = cJSON_GetArraySize(json) == 10 &&
        field_text(json, "router_ssid", candidate.router_ssid, sizeof(candidate.router_ssid), false) &&
        field_text(json, "router_password", candidate.router_password, sizeof(candidate.router_password), true) &&
        field_text(json, "ap_ssid", candidate.ap_ssid, sizeof(candidate.ap_ssid), false) &&
        field_text(json, "ap_password", candidate.ap_password, sizeof(candidate.ap_password), true) &&
        field_bool(json, "hidden", &candidate.hidden) && field_bool(json, "sharing", &candidate.sharing) &&
        field_bool(json, "power_save", &candidate.power_save) && field_integer(json, "max_clients", &candidate.max_clients) &&
        field_integer(json, "channel", &candidate.channel) && field_integer(json, "bandwidth", &candidate.bandwidth);
    cJSON_Delete(json);
    const char *error = valid ? settings_validate(&candidate) : "Missing, oversized, unknown or incorrectly typed setting";
    if (error) return message(req, "400 Bad Request", error);
    if (settings_save(&candidate) != ESP_OK) return message(req, "500 Internal Server Error", "Could not persist settings; current settings remain active");
    return restart_response(req);
}

static esp_err_t clients_get(httpd_req_t *req)
{
    if (!authorize(req)) return ESP_OK;
    device_rule_t rules[DEVICE_RULE_LIMIT];
    size_t count = device_policy_snapshot(rules, DEVICE_RULE_LIMIT);
    cJSON *json = cJSON_CreateObject();
    if (!json) return message(req, "500 Internal Server Error", "Out of memory");
    cJSON *list = cJSON_AddArrayToObject(json, "rules");
    cJSON_AddNumberToObject(json, "limit", DEVICE_RULE_LIMIT);
    for (size_t i = 0; list && i < count; ++i) {
        cJSON *rule = cJSON_CreateObject();
        if (!rule) break;
        char mac[18]; snprintf(mac, sizeof(mac), MACSTR, MAC2STR(rules[i].mac));
        cJSON_AddStringToObject(rule, "mac", mac);
        cJSON_AddStringToObject(rule, "name", rules[i].name);
        cJSON_AddBoolToObject(rule, "blocked", rules[i].blocked);
        cJSON_AddItemToArray(list, rule);
    }
    return json_send(req, json, "200 OK");
}

static esp_err_t client_post(httpd_req_t *req)
{
    if (!authorize(req)) return ESP_OK;
    if (restart_pending) return message(req, "409 Conflict", "Restart pending; retry after reconnecting");
    cJSON *json = read_json(req);
    if (!json) return ESP_OK;
    cJSON *action = cJSON_GetObjectItemCaseSensitive(json, "action");
    cJSON *mac_value = cJSON_GetObjectItemCaseSensitive(json, "mac");
    uint8_t mac[6];
    if (!cJSON_IsString(action) || !cJSON_IsString(mac_value) || !device_parse_mac(mac_value->valuestring, mac)) {
        cJSON_Delete(json); return message(req, "400 Bad Request", "A valid unicast MAC address and action are required");
    }
    esp_err_t err = ESP_ERR_INVALID_ARG;
    if (!strcmp(action->valuestring, "save") && cJSON_GetArraySize(json) == 4) {
        cJSON *name = cJSON_GetObjectItemCaseSensitive(json, "name");
        cJSON *blocked = cJSON_GetObjectItemCaseSensitive(json, "blocked");
        if (cJSON_IsString(name) && cJSON_IsBool(blocked)) err = device_policy_save(mac, name->valuestring, cJSON_IsTrue(blocked));
    } else if (!strcmp(action->valuestring, "disconnect") && cJSON_GetArraySize(json) == 2) err = device_policy_disconnect(mac);
    else if (!strcmp(action->valuestring, "forget") && cJSON_GetArraySize(json) == 2) err = device_policy_forget(mac);
    cJSON_Delete(json);
    if (err == ESP_ERR_NOT_FOUND) return message(req, "404 Not Found", "Device is no longer connected or its saved rule does not exist");
    if (err == ESP_ERR_NO_MEM) return message(req, "409 Conflict", "Saved device limit reached (32). Forget an old rule first.");
    if (err == ESP_ERR_INVALID_STATE) return message(req, "409 Conflict", "Another disconnect is pending");
    if (err == ESP_ERR_INVALID_ARG) return message(req, "400 Bad Request", "Invalid action or name (maximum 32 bytes, no control characters)");
    if (err != ESP_OK) return message(req, "500 Internal Server Error", "Device change could not be saved");
    return message(req, "200 OK", "Device action accepted. Disconnects may take a few seconds.");
}

static esp_err_t system_post(httpd_req_t *req)
{
    if (!authorize(req)) return ESP_OK;
    if (restart_pending) return message(req, "409 Conflict", "A restart is already pending");
    cJSON *json = read_json(req);
    if (!json) return ESP_OK;
    cJSON *action = cJSON_GetObjectItemCaseSensitive(json, "action");
    bool restart = cJSON_IsString(action) && !strcmp(action->valuestring, "restart");
    bool reset = cJSON_IsString(action) && !strcmp(action->valuestring, "restore_network_defaults");
    bool valid = cJSON_GetArraySize(json) == 1 && (restart || reset);
    cJSON_Delete(json);
    if (!valid) return message(req, "400 Bad Request", "Unknown system action");
    if (reset) {
        repeater_settings_t defaults; settings_defaults(&defaults);
        if (settings_save(&defaults) != ESP_OK) return message(req, "500 Internal Server Error", "Could not save defaults");
    }
    return restart_response(req);
}

esp_err_t web_admin_register(httpd_handle_t server)
{
    esp_timer_create_args_t args = {.callback = restart_callback, .name = "web_restart"};
    esp_err_t err = esp_timer_create(&args, &restart_timer);
    if (err != ESP_OK) return err;
    const httpd_uri_t routes[] = {
        {.uri = "/api/settings", .method = HTTP_GET, .handler = settings_get},
        {.uri = "/api/settings", .method = HTTP_POST, .handler = settings_post},
        {.uri = "/api/clients", .method = HTTP_GET, .handler = clients_get},
        {.uri = "/api/client", .method = HTTP_POST, .handler = client_post},
        {.uri = "/api/system", .method = HTTP_POST, .handler = system_post},
    };
    for (size_t i = 0; i < sizeof(routes)/sizeof(routes[0]); ++i) {
        err = httpd_register_uri_handler(server, &routes[i]);
        if (err != ESP_OK) { esp_timer_delete(restart_timer); restart_timer = NULL; return err; }
    }
    return ESP_OK;
}
