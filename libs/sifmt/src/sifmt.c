#include <sifmt/sifmt.h>

#include <float.h>
#include <stdint.h>
#include <stdio.h>

#define SIFMT_ROUND_EXACT_MAX 9007199254740991.0

static bool sifmt_mode_valid(SifmtPrefixMode mode)
{
    return mode == SIFMT_PREFIX_AUTO || mode == SIFMT_PREFIX_FIXED;
}

static bool sifmt_finite(double value)
{
    return value == value && value <= DBL_MAX && value >= -DBL_MAX;
}

static double sifmt_abs(double value)
{
    return value < 0.0 ? -value : value;
}

static SifmtPrefix sifmt_prefix_from_exponent(int exponent)
{
    switch (exponent) {
    case -30:
        return SIFMT_PREFIX_QUECTO;
    case -27:
        return SIFMT_PREFIX_RONTO;
    case -24:
        return SIFMT_PREFIX_YOCTO;
    case -21:
        return SIFMT_PREFIX_ZEPTO;
    case -18:
        return SIFMT_PREFIX_ATTO;
    case -15:
        return SIFMT_PREFIX_FEMTO;
    case -12:
        return SIFMT_PREFIX_PICO;
    case -9:
        return SIFMT_PREFIX_NANO;
    case -6:
        return SIFMT_PREFIX_MICRO;
    case -3:
        return SIFMT_PREFIX_MILLI;
    case 0:
        return SIFMT_PREFIX_NONE;
    case 3:
        return SIFMT_PREFIX_KILO;
    case 6:
        return SIFMT_PREFIX_MEGA;
    case 9:
        return SIFMT_PREFIX_GIGA;
    case 12:
        return SIFMT_PREFIX_TERA;
    case 15:
        return SIFMT_PREFIX_PETA;
    case 18:
        return SIFMT_PREFIX_EXA;
    case 21:
        return SIFMT_PREFIX_ZETTA;
    case 24:
        return SIFMT_PREFIX_YOTTA;
    case 27:
        return SIFMT_PREFIX_RONNA;
    case 30:
        return SIFMT_PREFIX_QUETTA;
    default:
        return SIFMT_PREFIX_NONE;
    }
}

bool sifmt_prefix_valid(SifmtPrefix prefix)
{
    switch (prefix) {
    case SIFMT_PREFIX_QUECTO:
    case SIFMT_PREFIX_RONTO:
    case SIFMT_PREFIX_YOCTO:
    case SIFMT_PREFIX_ZEPTO:
    case SIFMT_PREFIX_ATTO:
    case SIFMT_PREFIX_FEMTO:
    case SIFMT_PREFIX_PICO:
    case SIFMT_PREFIX_NANO:
    case SIFMT_PREFIX_MICRO:
    case SIFMT_PREFIX_MILLI:
    case SIFMT_PREFIX_NONE:
    case SIFMT_PREFIX_KILO:
    case SIFMT_PREFIX_MEGA:
    case SIFMT_PREFIX_GIGA:
    case SIFMT_PREFIX_TERA:
    case SIFMT_PREFIX_PETA:
    case SIFMT_PREFIX_EXA:
    case SIFMT_PREFIX_ZETTA:
    case SIFMT_PREFIX_YOTTA:
    case SIFMT_PREFIX_RONNA:
    case SIFMT_PREFIX_QUETTA:
        return true;
    default:
        return false;
    }
}

double sifmt_scale_for_prefix(SifmtPrefix prefix)
{
    switch (prefix) {
    case SIFMT_PREFIX_QUECTO:
        return 1e-30;
    case SIFMT_PREFIX_RONTO:
        return 1e-27;
    case SIFMT_PREFIX_YOCTO:
        return 1e-24;
    case SIFMT_PREFIX_ZEPTO:
        return 1e-21;
    case SIFMT_PREFIX_ATTO:
        return 1e-18;
    case SIFMT_PREFIX_FEMTO:
        return 1e-15;
    case SIFMT_PREFIX_PICO:
        return 1e-12;
    case SIFMT_PREFIX_NANO:
        return 1e-9;
    case SIFMT_PREFIX_MICRO:
        return 1e-6;
    case SIFMT_PREFIX_MILLI:
        return 1e-3;
    case SIFMT_PREFIX_NONE:
        return 1.0;
    case SIFMT_PREFIX_KILO:
        return 1e3;
    case SIFMT_PREFIX_MEGA:
        return 1e6;
    case SIFMT_PREFIX_GIGA:
        return 1e9;
    case SIFMT_PREFIX_TERA:
        return 1e12;
    case SIFMT_PREFIX_PETA:
        return 1e15;
    case SIFMT_PREFIX_EXA:
        return 1e18;
    case SIFMT_PREFIX_ZETTA:
        return 1e21;
    case SIFMT_PREFIX_YOTTA:
        return 1e24;
    case SIFMT_PREFIX_RONNA:
        return 1e27;
    case SIFMT_PREFIX_QUETTA:
        return 1e30;
    default:
        return 0.0;
    }
}

const char *sifmt_prefix_symbol(SifmtPrefix prefix)
{
    switch (prefix) {
    case SIFMT_PREFIX_QUECTO:
        return "q";
    case SIFMT_PREFIX_RONTO:
        return "r";
    case SIFMT_PREFIX_YOCTO:
        return "y";
    case SIFMT_PREFIX_ZEPTO:
        return "z";
    case SIFMT_PREFIX_ATTO:
        return "a";
    case SIFMT_PREFIX_FEMTO:
        return "f";
    case SIFMT_PREFIX_PICO:
        return "p";
    case SIFMT_PREFIX_NANO:
        return "n";
    case SIFMT_PREFIX_MICRO:
        return "u";
    case SIFMT_PREFIX_MILLI:
        return "m";
    case SIFMT_PREFIX_NONE:
        return "";
    case SIFMT_PREFIX_KILO:
        return "k";
    case SIFMT_PREFIX_MEGA:
        return "M";
    case SIFMT_PREFIX_GIGA:
        return "G";
    case SIFMT_PREFIX_TERA:
        return "T";
    case SIFMT_PREFIX_PETA:
        return "P";
    case SIFMT_PREFIX_EXA:
        return "E";
    case SIFMT_PREFIX_ZETTA:
        return "Z";
    case SIFMT_PREFIX_YOTTA:
        return "Y";
    case SIFMT_PREFIX_RONNA:
        return "R";
    case SIFMT_PREFIX_QUETTA:
        return "Q";
    default:
        return NULL;
    }
}

SifmtPrefix sifmt_auto_prefix_f64(double value)
{
    double magnitude = value;
    int exponent = 0;

    if (!sifmt_finite(magnitude)) {
        return SIFMT_PREFIX_NONE;
    }
    if (magnitude < 0.0) {
        magnitude = -magnitude;
    }
    if (!(magnitude > 0.0)) {
        return SIFMT_PREFIX_NONE;
    }

    if (magnitude >= 1000.0) {
        while (magnitude >= 1000.0 && exponent < 30) {
            magnitude /= 1000.0;
            exponent += 3;
        }
    } else if (magnitude < 1.0) {
        while (magnitude < 1.0 && exponent > -30) {
            magnitude *= 1000.0;
            exponent -= 3;
        }
    }

    return sifmt_prefix_from_exponent(exponent);
}

static double sifmt_pow10_int(int exponent)
{
    double result = 1.0;

    if (exponent > 0) {
        for (int i = 0; i < exponent; ++i) {
            result *= 10.0;
        }
    } else {
        for (int i = 0; i > exponent; --i) {
            result /= 10.0;
        }
    }
    return result;
}

static int sifmt_decimal_exponent(double magnitude)
{
    int exponent = 0;

    if (!(magnitude > 0.0) || !sifmt_finite(magnitude)) {
        return 0;
    }

    if (magnitude >= 10.0) {
        while (magnitude >= 10.0 && exponent < 308) {
            magnitude /= 10.0;
            ++exponent;
        }
    } else if (magnitude < 1.0) {
        while (magnitude < 1.0 && exponent > -308) {
            magnitude *= 10.0;
            --exponent;
        }
    }

    return exponent;
}

static double sifmt_round_integer(double value)
{
    double magnitude = sifmt_abs(value);
    uint64_t rounded = 0;

    if (!sifmt_finite(value) || magnitude > SIFMT_ROUND_EXACT_MAX) {
        return value;
    }

    rounded = (uint64_t)(magnitude + 0.5);
    return value < 0.0 ? -(double)rounded : (double)rounded;
}

static double sifmt_round_at_decimals(double value, int decimals)
{
    double unit = 0.0;

    if (!sifmt_finite(value)) {
        return value;
    }

    unit = sifmt_pow10_int(-decimals);
    if (!(unit > 0.0) || !sifmt_finite(unit)) {
        return value;
    }

    return sifmt_round_integer(value / unit) * unit;
}

static int sifmt_decimals_for_significant_digits(double value, int significant_digits)
{
    double magnitude = sifmt_abs(value);
    int exponent = 0;
    int decimals = 0;
    double rounded = 0.0;
    int rounded_exponent = 0;

    if (!(magnitude > 0.0) || !sifmt_finite(magnitude)) {
        return significant_digits - 1;
    }

    exponent = sifmt_decimal_exponent(magnitude);
    decimals = significant_digits - exponent - 1;
    rounded = sifmt_round_at_decimals(value, decimals);
    rounded_exponent = sifmt_decimal_exponent(sifmt_abs(rounded));
    if (rounded_exponent != exponent) {
        decimals = significant_digits - rounded_exponent - 1;
    }

    return decimals;
}

static double sifmt_rounded_for_significant_digits(double value, int significant_digits, int *out_decimals)
{
    int decimals = sifmt_decimals_for_significant_digits(value, significant_digits);

    if (out_decimals != NULL) {
        *out_decimals = decimals > 0 ? decimals : 0;
    }
    return sifmt_round_at_decimals(value, decimals);
}

static void sifmt_adjust_auto_prefix_for_rounding(SifmtPrefix *prefix, double value, int significant_digits)
{
    double scale = 0.0;
    double scaled = 0.0;
    double rounded = 0.0;

    if (prefix == NULL || *prefix >= SIFMT_PREFIX_QUETTA) {
        return;
    }

    scale = sifmt_scale_for_prefix(*prefix);
    if (!(scale > 0.0)) {
        return;
    }

    scaled = value / scale;
    rounded = sifmt_rounded_for_significant_digits(scaled, significant_digits, NULL);
    if (sifmt_abs(rounded) >= 1000.0) {
        *prefix = sifmt_prefix_from_exponent((int)*prefix + 3);
    }
}

static TgResult sifmt_format(
    char *out,
    size_t out_len,
    double value,
    int significant_digits,
    const char *unit,
    SifmtPrefixMode mode,
    SifmtPrefix prefix
)
{
    SifmtPrefix actual_prefix = prefix;
    const char *prefix_symbol = NULL;
    const char *unit_text = unit != NULL ? unit : "";
    double scale = 0.0;
    double scaled = 0.0;
    int decimals = 0;
    int written = 0;

    if (out == NULL ||
        out_len == 0 ||
        significant_digits <= 0 ||
        significant_digits > SIFMT_SIGNIFICANT_DIGITS_MAX) {
        return TG_ERR_INVALID;
    }
    if (!sifmt_mode_valid(mode)) {
        return TG_ERR_INVALID;
    }

    if (mode == SIFMT_PREFIX_AUTO) {
        actual_prefix = sifmt_auto_prefix_f64(value);
        sifmt_adjust_auto_prefix_for_rounding(&actual_prefix, value, significant_digits);
    } else if (!sifmt_prefix_valid(prefix)) {
        return TG_ERR_INVALID;
    }

    scale = sifmt_scale_for_prefix(actual_prefix);
    prefix_symbol = sifmt_prefix_symbol(actual_prefix);
    if (scale == 0.0 || prefix_symbol == NULL) {
        return TG_ERR_INVALID;
    }

    scaled = value / scale;
    scaled = sifmt_rounded_for_significant_digits(scaled, significant_digits, &decimals);
    if (prefix_symbol[0] != '\0' || unit_text[0] != '\0') {
        written = snprintf(out, out_len, "%.*f %s%s", decimals, scaled, prefix_symbol, unit_text);
    } else {
        written = snprintf(out, out_len, "%.*f", decimals, scaled);
    }

    if (written < 0) {
        return TG_ERR;
    }
    if ((size_t)written >= out_len) {
        return TG_ERR;
    }

    return TG_OK;
}

TgResult sifmt_f32(
    char *out,
    size_t out_len,
    float value,
    int significant_digits,
    const char *unit,
    SifmtPrefixMode mode,
    SifmtPrefix prefix
)
{
    return sifmt_format(out, out_len, (double)value, significant_digits, unit, mode, prefix);
}

TgResult sifmt_f64(
    char *out,
    size_t out_len,
    double value,
    int significant_digits,
    const char *unit,
    SifmtPrefixMode mode,
    SifmtPrefix prefix
)
{
    return sifmt_format(out, out_len, value, significant_digits, unit, mode, prefix);
}
