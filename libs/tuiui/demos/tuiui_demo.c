#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <time.h>

#include <sifmt/sifmt.h>
#include <tui/tui.h>
#include <tuiui/tuiui.h>

enum {
    PAGE_OVERVIEW = 1,
    PAGE_METRICS = 2,
    PAGE_SETTINGS = 3,

    WIN_NAV_OVERVIEW = 100,
    WIN_NAV_METRICS = 101,
    WIN_NAV_SETTINGS = 102,
    WIN_OVERVIEW = 110,
    WIN_HELP = 111,
    WIN_METRICS = 120,
    WIN_SETTINGS = 130,

    CTRL_NAV_OVERVIEW_1 = 1000,
    CTRL_NAV_METRICS_1 = 1001,
    CTRL_NAV_SETTINGS_1 = 1002,
    CTRL_NAV_OVERVIEW_2 = 1010,
    CTRL_NAV_METRICS_2 = 1011,
    CTRL_NAV_SETTINGS_2 = 1012,
    CTRL_NAV_OVERVIEW_3 = 1020,
    CTRL_NAV_METRICS_3 = 1021,
    CTRL_NAV_SETTINGS_3 = 1022,

    CTRL_HOME_TITLE = 1100,
    CTRL_HOME_RATE = 1101,
    CTRL_HOME_POWER = 1102,
    CTRL_HOME_HINT = 1103,
    CTRL_HELP_1 = 1110,
    CTRL_HELP_2 = 1111,
    CTRL_HELP_3 = 1112,

    CTRL_SPEED = 1200,
    CTRL_POWER = 1201,
    CTRL_LATENCY = 1202,
    CTRL_STORAGE = 1203,
    CTRL_FIXED_SCALE = 1204,
    CTRL_LOAD_METER = 1205,

    CTRL_GRID = 1300,
    CTRL_LIMITER = 1301,
    CTRL_RESET = 1302,
    CTRL_SETTINGS_HINT = 1303
};

typedef struct DemoMeter {
    double value;
    const char *label;
} DemoMeter;

static void demo_sleep(void)
{
    struct timespec ts;
    ts.tv_sec = 0;
    ts.tv_nsec = 33333333;
    nanosleep(&ts, NULL);
}

static void draw_meter(TuiUiContext *ui, const TuiUiControl *control, TgRecti rect, void *user_data)
{
    (void)control;

    DemoMeter *meter = user_data;
    if (meter == NULL || rect.w <= 0 || rect.h <= 0) {
        return;
    }

    if (meter->value < 0.0) {
        meter->value = 0.0;
    }
    if (meter->value > 1.0) {
        meter->value = 1.0;
    }

    TuiUiStyle track = {0xcbd5e1u, 0x26323au, TUI_STYLE_NONE};
    TuiUiStyle fill = {0xfef3c7u, 0x0f766eu, TUI_STYLE_BOLD};
    TuiUiStyle text = {0xf8fafcu, 0x181c20u, TUI_STYLE_BOLD};

    int bar_y = rect.y + rect.h / 2;
    int fill_w = (int)((double)rect.w * meter->value);
    tuiui_draw_fill(ui, (TgRecti){rect.x, bar_y, rect.w, 1}, track);
    tuiui_draw_fill(ui, (TgRecti){rect.x, bar_y, fill_w, 1}, fill);
    tuiui_draw_text(ui, rect.x, rect.y, meter->label, text);
}

static TgResult add_nav(TuiUiContext *ui, TuiUiId page, TuiUiId window, TuiUiId base)
{
    TgResult result = tuiui_add_window(
        ui,
        page,
        window,
        (TgRecti){1, 0, 90, 5},
        "Pages",
        TUIUI_WINDOW_BORDER | TUIUI_WINDOW_TITLE
    );
    if (result != TG_OK) {
        return result;
    }

    if (tuiui_add_page_button(ui, window, base + 0u, (TgRecti){1, 1, 18, 3}, "Overview", PAGE_OVERVIEW)
        != TG_OK) {
        return TG_ERR;
    }
    if (tuiui_add_page_button(ui, window, base + 1u, (TgRecti){21, 1, 18, 3}, "Metrics", PAGE_METRICS)
        != TG_OK) {
        return TG_ERR;
    }
    if (tuiui_add_page_button(ui, window, base + 2u, (TgRecti){41, 1, 18, 3}, "Settings", PAGE_SETTINGS)
        != TG_OK) {
        return TG_ERR;
    }
    return TG_OK;
}

static TgResult build_ui(TuiUiContext *ui, DemoMeter *load_meter)
{
    if (tuiui_add_page(ui, PAGE_OVERVIEW, "Overview") != TG_OK ||
        tuiui_add_page(ui, PAGE_METRICS, "Metrics") != TG_OK ||
        tuiui_add_page(ui, PAGE_SETTINGS, "Settings") != TG_OK) {
        return TG_ERR;
    }

    if (add_nav(ui, PAGE_OVERVIEW, WIN_NAV_OVERVIEW, CTRL_NAV_OVERVIEW_1) != TG_OK ||
        add_nav(ui, PAGE_METRICS, WIN_NAV_METRICS, CTRL_NAV_OVERVIEW_2) != TG_OK ||
        add_nav(ui, PAGE_SETTINGS, WIN_NAV_SETTINGS, CTRL_NAV_OVERVIEW_3) != TG_OK) {
        return TG_ERR;
    }

    if (tuiui_add_window(
        ui,
        PAGE_OVERVIEW,
        WIN_OVERVIEW,
        (TgRecti){1, 6, 58, 17},
        "Overview",
        TUIUI_WINDOW_BORDER | TUIUI_WINDOW_TITLE
    ) != TG_OK) {
        return TG_ERR;
    }
    if (tuiui_add_label(ui, WIN_OVERVIEW, CTRL_HOME_TITLE, (TgRecti){2, 1, 48, 1},
        "Retained-lite TUI controls over libs/tui") != TG_OK ||
        tuiui_add_value(ui, WIN_OVERVIEW, CTRL_HOME_RATE, (TgRecti){2, 4, 50, 1}, "Throughput", "")
            != TG_OK ||
        tuiui_add_value(ui, WIN_OVERVIEW, CTRL_HOME_POWER, (TgRecti){2, 6, 50, 1}, "Power", "")
            != TG_OK ||
        tuiui_add_label(ui, WIN_OVERVIEW, CTRL_HOME_HINT, (TgRecti){2, 10, 50, 1},
            "Use buttons, Left/Right, PageUp/PageDown, or Tab+Enter.") != TG_OK) {
        return TG_ERR;
    }

    if (tuiui_add_window(
        ui,
        PAGE_OVERVIEW,
        WIN_HELP,
        (TgRecti){60, 6, 31, 17},
        "Drag me",
        TUIUI_WINDOW_BORDER | TUIUI_WINDOW_TITLE | TUIUI_WINDOW_MOVABLE
    ) != TG_OK) {
        return TG_ERR;
    }
    if (tuiui_add_label(ui, WIN_HELP, CTRL_HELP_1, (TgRecti){2, 2, 25, 1}, "Mouse: click buttons") != TG_OK ||
        tuiui_add_label(ui, WIN_HELP, CTRL_HELP_2, (TgRecti){2, 4, 25, 1}, "Drag this title bar") != TG_OK ||
        tuiui_add_label(ui, WIN_HELP, CTRL_HELP_3, (TgRecti){2, 6, 25, 1}, "q or Esc exits") != TG_OK) {
        return TG_ERR;
    }

    if (tuiui_add_window(
        ui,
        PAGE_METRICS,
        WIN_METRICS,
        (TgRecti){1, 6, 90, 20},
        "Metrics formatted by libs/sifmt",
        TUIUI_WINDOW_BORDER | TUIUI_WINDOW_TITLE
    ) != TG_OK) {
        return TG_ERR;
    }
    if (tuiui_add_value(ui, WIN_METRICS, CTRL_SPEED, (TgRecti){3, 2, 80, 1}, "Network", "") != TG_OK ||
        tuiui_add_value(ui, WIN_METRICS, CTRL_POWER, (TgRecti){3, 4, 80, 1}, "Power", "") != TG_OK ||
        tuiui_add_value(ui, WIN_METRICS, CTRL_LATENCY, (TgRecti){3, 6, 80, 1}, "Frame latency", "")
            != TG_OK ||
        tuiui_add_value(ui, WIN_METRICS, CTRL_STORAGE, (TgRecti){3, 8, 80, 1}, "Storage", "") != TG_OK ||
        tuiui_add_checkbox(ui, WIN_METRICS, CTRL_FIXED_SCALE, (TgRecti){3, 11, 36, 1},
            "Force network to kilo prefix", false) != TG_OK ||
        tuiui_add_custom(ui, WIN_METRICS, CTRL_LOAD_METER, (TgRecti){3, 14, 80, 3}, TUIUI_CONTROL_NONE,
            draw_meter, NULL, load_meter) != TG_OK) {
        return TG_ERR;
    }

    if (tuiui_add_window(
        ui,
        PAGE_SETTINGS,
        WIN_SETTINGS,
        (TgRecti){1, 6, 90, 18},
        "Settings",
        TUIUI_WINDOW_BORDER | TUIUI_WINDOW_TITLE
    ) != TG_OK) {
        return TG_ERR;
    }
    if (tuiui_add_checkbox(ui, WIN_SETTINGS, CTRL_GRID, (TgRecti){3, 2, 40, 1}, "Show layout grid", true)
            != TG_OK ||
        tuiui_add_checkbox(ui, WIN_SETTINGS, CTRL_LIMITER, (TgRecti){3, 4, 40, 1}, "Limit demo counter", false)
            != TG_OK ||
        tuiui_add_button(ui, WIN_SETTINGS, CTRL_RESET, (TgRecti){3, 7, 18, 3}, "Reset") != TG_OK ||
        tuiui_add_label(ui, WIN_SETTINGS, CTRL_SETTINGS_HINT, (TgRecti){3, 12, 70, 1},
            "Checkboxes retain state across pages; Reset rewinds generated metrics.") != TG_OK) {
        return TG_ERR;
    }

    return tuiui_set_page(ui, PAGE_OVERVIEW);
}

static void update_metric_text(TuiUiContext *ui, unsigned frame, DemoMeter *load_meter)
{
    static char speed_text[64];
    static char power_text[64];
    static char latency_text[64];
    static char storage_text[64];

    unsigned phase = frame % 240u;
    double ramp = phase < 120u ? (double)phase / 119.0 : (double)(239u - phase) / 119.0;
    if (ramp < 0.0) {
        ramp = 0.0;
    }
    if (ramp > 1.0) {
        ramp = 1.0;
    }

    bool fixed_scale = tuiui_checked(ui, CTRL_FIXED_SCALE);
    double speed = 750.0 + ramp * 3500000.0;
    double power = 1.8 + ramp * 75.0;
    double latency = 0.002 + (1.0 - ramp) * 0.014;
    double storage = 128000000.0 + (double)frame * 16384.0;

    (void)sifmt_f64(speed_text, sizeof(speed_text), speed, 3, "B/s",
        fixed_scale ? SIFMT_PREFIX_FIXED : SIFMT_PREFIX_AUTO,
        fixed_scale ? SIFMT_PREFIX_KILO : SIFMT_PREFIX_NONE);
    (void)sifmt_f64(power_text, sizeof(power_text), power, 3, "W", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE);
    (void)sifmt_f64(latency_text, sizeof(latency_text), latency, 3, "s", SIFMT_PREFIX_FIXED, SIFMT_PREFIX_MILLI);
    (void)sifmt_f64(storage_text, sizeof(storage_text), storage, 3, "B", SIFMT_PREFIX_AUTO, SIFMT_PREFIX_NONE);

    (void)tuiui_set_control_value(ui, CTRL_HOME_RATE, speed_text);
    (void)tuiui_set_control_value(ui, CTRL_HOME_POWER, power_text);
    (void)tuiui_set_control_value(ui, CTRL_SPEED, speed_text);
    (void)tuiui_set_control_value(ui, CTRL_POWER, power_text);
    (void)tuiui_set_control_value(ui, CTRL_LATENCY, latency_text);
    (void)tuiui_set_control_value(ui, CTRL_STORAGE, storage_text);

    load_meter->value = ramp;
}

int main(void)
{
    TgResult result = tui_init((TgSizei){92, 28});
    if (result != TG_OK) {
        fprintf(stderr, "tui_init failed: %d\n", result);
        return 1;
    }

    TuiUiContext ui;
    DemoMeter load_meter = {0.0, "Generated load"};
    tuiui_init(&ui);

    if (build_ui(&ui, &load_meter) != TG_OK) {
        tui_shutdown();
        fprintf(stderr, "failed to build tuiui demo\n");
        return 1;
    }

    unsigned frame = 0;
    for (;;) {
        tuiui_begin_frame(&ui);
        if (tuiui_input(&ui)->escape_clicked || tui_char_clicked('q')) {
            break;
        }
        if (tui_char_clicked('1')) {
            (void)tuiui_set_page(&ui, PAGE_OVERVIEW);
        } else if (tui_char_clicked('2')) {
            (void)tuiui_set_page(&ui, PAGE_METRICS);
        } else if (tui_char_clicked('3')) {
            (void)tuiui_set_page(&ui, PAGE_SETTINGS);
        }

        tuiui_update(&ui);
        if (tuiui_clicked(&ui, CTRL_RESET)) {
            frame = 0;
        }

        if (tuiui_checked(&ui, CTRL_LIMITER) && frame > 600u) {
            frame = 0;
        }

        update_metric_text(&ui, frame, &load_meter);

        tui_clear();
        if (tuiui_draw(&ui) != TG_OK) {
            break;
        }
        if (tui_present() != TG_OK) {
            break;
        }

        ++frame;
        demo_sleep();
    }

    tui_shutdown();
    return 0;
}
