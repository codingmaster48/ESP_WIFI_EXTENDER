#pragma once
#include "app/repeater_context.h"

// DHCP DNS and NAPT lifecycle. Caller holds ctx->lock for both functions.
void internet_sharing_update_locked(repeater_context_t *ctx);
void internet_sharing_disable_locked(repeater_context_t *ctx);
