#pragma once
#include "app/repeater_context.h"

// Call once after NVS/context initialization, before the app loop.
// Registers event handlers, configures STA/AP and starts the Wi-Fi driver.
void wifi_manager_start(repeater_context_t *ctx);
// Service delayed reconnects; caller holds ctx->lock.
void wifi_manager_poll_locked(repeater_context_t *ctx, TickType_t now);
