#include <assert.h>
#include <math.h>
#include <string.h>

#include <sifmt/sifmt.h>

static void expect_f64(
    double value,
    int significant_digits,
    const char *unit,
    SifmtPrefixMode mode,
    SifmtPrefix prefix,
    const char *expected
)
{
    char out[64] = {0};

    assert(tg_result_ok(sifmt_f64(out, sizeof(out), value, significant_digits, unit, mode, prefix)));
    assert(strcmp(out, expected) == 0);
}

static void expect_f32(
    float value,
    int significant_digits,
    const char *unit,
    SifmtPrefixMode mode,
    SifmtPrefix prefix,
    const char *expected
)
{
    char out[64] = {0};

    assert(tg_result_ok(sifmt_f32(out, sizeof(out), value, significant_digits, unit, mode, prefix)));
    assert(strcmp(out, expected) == 0);
}

int main(void)
{
    char tiny[4] = {0};
    char out[64] = {0};

    expect_f64(999.0, 3, "Hz", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE, "999 Hz");
    expect_f64(1000.0, 3, "Hz", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE, "1.00 kHz");
    expect_f64(1500000.0, 3, "Hz", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE, "1.50 MHz");
    expect_f64(0.0012, 2, "V", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE, "1.2 mV");
    expect_f64(-1500.0, 2, "W", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE, "-1.5 kW");
    expect_f64(0.0, 3, "s", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE, "0.00 s");
    expect_f64(42000.0, 3, "", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE, "42.0 k");
    expect_f64(42.0, 2, NULL, SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE, "42");
    expect_f64(999.9, 3, "Hz", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE, "1.00 kHz");
    expect_f64(0.9999, 3, "Hz", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE, "1.00 Hz");

    expect_f64(0.0012, 2, "V", SIFMT_PREFIX_FIXED, SIFMT_PREFIX_MILLI, "1.2 mV");
    expect_f64(0.001234, 2, "V", SIFMT_PREFIX_FIXED, SIFMT_PREFIX_NONE, "0.0012 V");
    expect_f64(12345.0, 3, "V", SIFMT_PREFIX_FIXED, SIFMT_PREFIX_NONE, "12300 V");
    expect_f64(0.00000123, 3, "F", SIFMT_PREFIX_FIXED, SIFMT_PREFIX_MICRO, "1.23 uF");
    expect_f64(1530.0, 4, "Hz", SIFMT_PREFIX_FIXED, SIFMT_PREFIX_KILO, "1.530 kHz");
    expect_f32(1500.0f, 2, "g", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE, "1.5 kg");

    assert(sifmt_auto_prefix_f64(0.0) == SIFMT_PREFIX_NONE);
    assert(sifmt_auto_prefix_f64(INFINITY) == SIFMT_PREFIX_NONE);
    assert(sifmt_auto_prefix_f64(NAN) == SIFMT_PREFIX_NONE);
    assert(sifmt_auto_prefix_f64(1e31) == SIFMT_PREFIX_QUETTA);
    assert(sifmt_auto_prefix_f64(1e-31) == SIFMT_PREFIX_QUECTO);

    assert(sifmt_prefix_valid(SIFMT_PREFIX_KILO));
    assert(!sifmt_prefix_valid((SifmtPrefix)1));
    assert(sifmt_scale_for_prefix(SIFMT_PREFIX_KILO) == 1000.0);
    assert(sifmt_scale_for_prefix((SifmtPrefix)1) == 0.0);
    assert(strcmp(sifmt_prefix_symbol(SIFMT_PREFIX_MICRO), "u") == 0);
    assert(sifmt_prefix_symbol((SifmtPrefix)1) == NULL);

    assert(sifmt_f64(NULL, sizeof(out), 1.0, 1, "V", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE)
        == TG_ERR_INVALID);
    assert(sifmt_f64(out, 0, 1.0, 1, "V", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE)
        == TG_ERR_INVALID);
    assert(sifmt_f64(out, sizeof(out), 1.0, 0, "V", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE)
        == TG_ERR_INVALID);
    assert(sifmt_f64(out, sizeof(out), 1.0, -1, "V", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE)
        == TG_ERR_INVALID);
    assert(sifmt_f64(out, sizeof(out), 1.0, SIFMT_SIGNIFICANT_DIGITS_MAX + 1, "V",
        SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE)
        == TG_ERR_INVALID);
    assert(sifmt_f64(out, sizeof(out), 1.0, 1, "V", (SifmtPrefixMode)99, SIFMT_PREFIX_NONE)
        == TG_ERR_INVALID);
    assert(sifmt_f64(out, sizeof(out), 1.0, 1, "V", SIFMT_PREFIX_FIXED, (SifmtPrefix)1)
        == TG_ERR_INVALID);
    assert(tg_result_err(sifmt_f64(tiny, sizeof(tiny), 1500.0, 3, "Hz", SIFMT_PREFIX_AUTO,
        SIFMT_PREFIX_NONE)));

    return 0;
}
