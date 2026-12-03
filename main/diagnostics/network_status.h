#pragma once
#include "app/repeater_context.h"

// Logs current network/client state. Caller holds ctx->lock.
void network_status_print_locked(const repeater_context_t *ctx);
