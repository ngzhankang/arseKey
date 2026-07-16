#include <assert.h>

#include <tuiui/tuiui.h>

enum {
    PAGE_MAIN = 1,
    PAGE_STATS = 2,
    WIN_MAIN = 10,
    WIN_STATS = 11,
    CTRL_GO = 100,
    CTRL_FLAG = 101,
    CTRL_VALUE = 102,
    CTRL_BACK = 103
};

int main(void)
{
    TuiUiContext ui;
    tuiui_init(&ui);

    assert(tuiui_active_page(&ui) == TUIUI_ID_NONE);
    assert(tuiui_add_page(&ui, PAGE_MAIN, "Main") == TG_OK);
    assert(tuiui_active_page(&ui) == PAGE_MAIN);
    assert(tuiui_add_page(&ui, PAGE_STATS, "Stats") == TG_OK);
    assert(tuiui_add_page(&ui, PAGE_STATS, "Dup") == TG_ERR_INVALID);

    assert(tuiui_add_window(
        &ui,
        PAGE_MAIN,
        WIN_MAIN,
        (TgRecti){0, 0, 30, 10},
        "Main",
        TUIUI_WINDOW_BORDER | TUIUI_WINDOW_TITLE
    ) == TG_OK);
    assert(tuiui_add_window(
        &ui,
        PAGE_STATS,
        WIN_STATS,
        (TgRecti){0, 0, 30, 10},
        "Stats",
        TUIUI_WINDOW_BORDER | TUIUI_WINDOW_TITLE
    ) == TG_OK);

    assert(tuiui_add_page_button(&ui, WIN_MAIN, CTRL_GO, (TgRecti){1, 1, 10, 3}, "Stats", PAGE_STATS)
        == TG_OK);
    assert(tuiui_add_checkbox(&ui, WIN_MAIN, CTRL_FLAG, (TgRecti){1, 5, 20, 1}, "Enabled", true)
        == TG_OK);
    assert(tuiui_add_value(&ui, WIN_MAIN, CTRL_VALUE, (TgRecti){1, 7, 20, 1}, "Rate", "1.0 kHz")
        == TG_OK);
    assert(tuiui_add_page_button(&ui, WIN_STATS, CTRL_BACK, (TgRecti){1, 1, 10, 3}, "Main", PAGE_MAIN)
        == TG_OK);

    assert(tuiui_set_page(&ui, PAGE_MAIN) == TG_OK);
    assert(tuiui_focused(&ui, CTRL_GO));
    tuiui_focus_next(&ui);
    assert(tuiui_focused(&ui, CTRL_FLAG));
    tuiui_focus_prev(&ui);
    assert(tuiui_focused(&ui, CTRL_GO));

    assert(tuiui_checked(&ui, CTRL_FLAG));
    assert(tuiui_set_checkbox(&ui, CTRL_FLAG, false) == TG_OK);
    assert(!tuiui_checked(&ui, CTRL_FLAG));
    assert(tuiui_changed(&ui, CTRL_FLAG));

    assert(tuiui_set_control_text(&ui, CTRL_VALUE, "Clock") == TG_OK);
    assert(tuiui_set_control_value(&ui, CTRL_VALUE, "2.0 MHz") == TG_OK);
    assert(tuiui_find_control(&ui, CTRL_VALUE)->text != NULL);
    assert(tuiui_find_control(&ui, CTRL_VALUE)->value != NULL);

    tuiui_next_page(&ui);
    assert(tuiui_active_page(&ui) == PAGE_STATS);
    assert(tuiui_focused(&ui, CTRL_BACK));
    tuiui_prev_page(&ui);
    assert(tuiui_active_page(&ui) == PAGE_MAIN);

    assert(tuiui_set_page(&ui, 999u) == TG_ERR_INVALID);
    assert(tuiui_draw(&ui) == TG_ERR_INVALID);

    return 0;
}
