#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <string.h>
#include <time.h>

#include <tui/tui.h>

static void demo_sleep(void)
{
    struct timespec ts;
    ts.tv_sec = 0;
    ts.tv_nsec = 16666666;
    nanosleep(&ts, NULL);
}

static void put_text(int x, int y, const char *text, uint32_t fg, uint32_t bg, uint16_t style)
{
    if (y < 0 || y >= tui_height()) {
        return;
    }

    TuiCell *buffer = tui_get_buffer();
    for (int i = 0; text[i] != '\0' && x + i < tui_width(); ++i) {
        if (x + i < 0) {
            continue;
        }

        TuiCell *cell = &buffer[(size_t)y * (size_t)tui_width() + (size_t)(x + i)];
        memset(cell, 0, sizeof(*cell));
        cell->ch[0] = text[i];
        cell->width = 1;
        cell->fg = fg;
        cell->bg = bg;
        cell->style = style;
    }
}

int main(void)
{
    TgResult result = tui_init((TgSizei){64, 20});
    if (result != TG_OK) {
        fprintf(stderr, "tui_init failed: %d\n", result);
        return 1;
    }

    while (!tui_char_clicked('q') && !tui_key_clicked(TUI_KEY_ESCAPE)) {
        tui_clear();

        TuiMouseState mouse = tui_mouse();
        char line[128];
        snprintf(line,
                 sizeof(line),
                 "mouse=(%d,%d) left=%d click=%d drag=%d wheel=(%d,%d)",
                 mouse.x,
                 mouse.y,
                 mouse.down[TUI_MOUSE_LEFT],
                 mouse.clicked[TUI_MOUSE_LEFT],
                 mouse.dragged[TUI_MOUSE_LEFT],
                 mouse.wheel_x,
                 mouse.wheel_y);

        put_text(2, 2, "TUI demo: press q or Esc to quit", 0x7dd3fcu, TUI_COLOR_DEFAULT, TUI_STYLE_BOLD);
        put_text(2, 4, line, 0xf8fafcu, TUI_COLOR_DEFAULT, TUI_STYLE_NONE);
        put_text(2, 6, "Type keys to inspect click/repeat state.", 0xc4b5fdu, TUI_COLOR_DEFAULT, TUI_STYLE_NONE);

        if (tui_char_clicked('a')) {
            put_text(2, 8, "a clicked", 0x86efacu, TUI_COLOR_DEFAULT, TUI_STYLE_NONE);
        } else if (tui_char_repeated('a')) {
            put_text(2, 8, "a repeated", 0xfde68au, TUI_COLOR_DEFAULT, TUI_STYLE_NONE);
        }

        if (tui_present() != TG_OK) {
            break;
        }

        demo_sleep();
    }

    tui_shutdown();
    return 0;
}
