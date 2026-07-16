#include <stdio.h>

#include <sifmt/sifmt.h>

static void print_f64(double value, int significant_digits, const char *unit)
{
    char out[64] = {0};

    if (tg_result_ok(sifmt_f64(out, sizeof(out), value, significant_digits, unit, SIFMT_PREFIX_AUTO,
            SIFMT_PREFIX_NONE))) {
        printf("% .9g %-4s -> %s\n", value, unit != NULL ? unit : "", out);
    }
}

int main(void)
{
    char out[64] = {0};

    print_f64(999.0, 3, "Hz");
    print_f64(1530.0, 3, "Hz");
    print_f64(1500000.0, 3, "Hz");
    print_f64(0.0012, 2, "V");
    print_f64(-1500.0, 2, "W");
    print_f64(42.0, 2, NULL);

    if (tg_result_ok(sifmt_f64(out, sizeof(out), 0.00000123, 3, "F", SIFMT_PREFIX_FIXED,
            SIFMT_PREFIX_MICRO))) {
        printf("fixed micro -> %s\n", out);
    }
    if (tg_result_ok(sifmt_f32(out, sizeof(out), 1500.0f, 2, "g", SIFMT_PREFIX_AUTO,
            SIFMT_PREFIX_NONE))) {
        printf("f32 auto    -> %s\n", out);
    }

    return 0;
}
