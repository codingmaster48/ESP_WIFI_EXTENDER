#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#define DEVICE_RULE_LIMIT 32

typedef struct { uint8_t mac[6]; char name[33]; uint8_t blocked; } device_rule_t;
esp_err_t device_policy_init(void);
bool device_parse_mac(const char *text, uint8_t mac[6]);
bool device_policy_blocked(const uint8_t mac[6]);
size_t device_policy_snapshot(device_rule_t *out, size_t capacity);
esp_err_t device_policy_save(const uint8_t mac[6], const char *name, bool blocked);
esp_err_t device_policy_forget(const uint8_t mac[6]);
esp_err_t device_policy_disconnect(const uint8_t mac[6]);
// Called from the app loop, outside ctx->lock. Rejects blocked associations.
void device_policy_poll(void);
