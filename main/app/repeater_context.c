#include "app/repeater_context.h"
#include <string.h>

bool repeater_context_init(repeater_context_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->lock = xSemaphoreCreateMutex();
    return ctx->lock != NULL;
}
