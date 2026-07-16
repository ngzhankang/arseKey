#ifndef TG_RESULT_H
#define TG_RESULT_H

#include <stdbool.h>

typedef enum TgResult {
    TG_OK = 0,
    TG_ERR = -1,
    TG_ERR_INVALID = -2,
    TG_ERR_NOMEM = -3,
    TG_ERR_NOT_FOUND = -4,
    TG_ERR_UNSUPPORTED = -5
} TgResult;

static inline bool tg_result_ok(TgResult result)
{
    return result == TG_OK;
}

static inline bool tg_result_err(TgResult result)
{
    return result != TG_OK;
}

#endif

