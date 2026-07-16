#ifndef SIFMT_SIFMT_H
#define SIFMT_SIFMT_H

#include <tg/base.h>

#define SIFMT_SIGNIFICANT_DIGITS_MAX 15

typedef enum SifmtPrefixMode {
    SIFMT_PREFIX_AUTO = 0,
    SIFMT_PREFIX_FIXED
} SifmtPrefixMode;

typedef enum SifmtPrefix {
    SIFMT_PREFIX_QUECTO = -30,
    SIFMT_PREFIX_RONTO = -27,
    SIFMT_PREFIX_YOCTO = -24,
    SIFMT_PREFIX_ZEPTO = -21,
    SIFMT_PREFIX_ATTO = -18,
    SIFMT_PREFIX_FEMTO = -15,
    SIFMT_PREFIX_PICO = -12,
    SIFMT_PREFIX_NANO = -9,
    SIFMT_PREFIX_MICRO = -6,
    SIFMT_PREFIX_MILLI = -3,
    SIFMT_PREFIX_NONE = 0,
    SIFMT_PREFIX_KILO = 3,
    SIFMT_PREFIX_MEGA = 6,
    SIFMT_PREFIX_GIGA = 9,
    SIFMT_PREFIX_TERA = 12,
    SIFMT_PREFIX_PETA = 15,
    SIFMT_PREFIX_EXA = 18,
    SIFMT_PREFIX_ZETTA = 21,
    SIFMT_PREFIX_YOTTA = 24,
    SIFMT_PREFIX_RONNA = 27,
    SIFMT_PREFIX_QUETTA = 30
} SifmtPrefix;

TgResult sifmt_f32(
    char *out,
    size_t out_len,
    float value,
    int significant_digits,
    const char *unit,
    SifmtPrefixMode mode,
    SifmtPrefix prefix
);

TgResult sifmt_f64(
    char *out,
    size_t out_len,
    double value,
    int significant_digits,
    const char *unit,
    SifmtPrefixMode mode,
    SifmtPrefix prefix
);

SifmtPrefix sifmt_auto_prefix_f64(double value);
double sifmt_scale_for_prefix(SifmtPrefix prefix);
const char *sifmt_prefix_symbol(SifmtPrefix prefix);
bool sifmt_prefix_valid(SifmtPrefix prefix);

#endif
