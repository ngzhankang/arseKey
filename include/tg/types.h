#ifndef TG_TYPES_H
#define TG_TYPES_H

#include <stddef.h>
#include <stdint.h>

typedef struct TgVec2i {
    int32_t x;
    int32_t y;
} TgVec2i;

typedef struct TgSizei {
    int32_t w;
    int32_t h;
} TgSizei;

typedef struct TgRecti {
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
} TgRecti;

typedef struct TgStringView {
    const char *data;
    size_t len;
} TgStringView;

typedef struct TgBytes {
    const uint8_t *data;
    size_t len;
} TgBytes;

typedef struct TgMutBytes {
    uint8_t *data;
    size_t len;
} TgMutBytes;

#endif

