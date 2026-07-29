#include "adapters/tui_backend.h"

#include <string.h>

#include <tui.h>

static TuiKey dg_tuib_map_key(DgTuiKey key)
{
    switch (key) {
    case DG_TUIB_KEY_UP:
        return TUI_KEY_UP;
    case DG_TUIB_KEY_DOWN:
        return TUI_KEY_DOWN;
    case DG_TUIB_KEY_LEFT:
        return TUI_KEY_LEFT;
    case DG_TUIB_KEY_RIGHT:
        return TUI_KEY_RIGHT;
    case DG_TUIB_KEY_SPACE:
        return TUI_KEY_SPACE;
    case DG_TUIB_KEY_ENTER:
        return TUI_KEY_ENTER;
    case DG_TUIB_KEY_ESCAPE:
    default:
        return TUI_KEY_ESCAPE;
    }
}

int dg_tuib_init(int width, int height)
{
    TgSizei size = {width, height};
    return tg_result_ok(tui_init(size)) ? 0 : -1;
}

void dg_tuib_shutdown(void)
{
    tui_shutdown();
}

int dg_tuib_width(void)
{
    return tui_width();
}

int dg_tuib_height(void)
{
    return tui_height();
}

bool dg_tuib_key_clicked(DgTuiKey key)
{
    return tui_key_clicked(dg_tuib_map_key(key));
}

bool dg_tuib_key_active(DgTuiKey key)
{
    TuiKey mapped = dg_tuib_map_key(key);
    return tui_key_clicked(mapped) || tui_key_repeated(mapped);
}

bool dg_tuib_char_clicked(char character)
{
    return tui_char_clicked(character);
}

bool dg_tuib_char_active(char character)
{
    return tui_char_clicked(character) || tui_char_repeated(character);
}

int dg_tuib_present(const DgTuiCell *cells, size_t count, int width, int height)
{
    if (cells == NULL || width != tui_width() || height != tui_height()) {
        return -1;
    }

    TuiCell *output = tui_get_buffer();
    for (size_t i = 0u; i < count; ++i) {
        TuiCell *destination = &output[i];
        memset(destination, 0, sizeof(*destination));
        memcpy(destination->ch, cells[i].ch, sizeof(destination->ch));
        destination->width = cells[i].width;
        destination->fg = cells[i].fg;
        destination->bg = cells[i].bg;
        destination->style = cells[i].style;
    }
    return tg_result_ok(tui_present()) ? 0 : -1;
}
