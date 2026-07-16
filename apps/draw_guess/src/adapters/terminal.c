#include "adapters/terminal.h"

#include <string.h>

#include <tui/tui.h>

static bool dg_key_active(TuiKey key)
{
    return tui_key_clicked(key) || tui_key_repeated(key);
}

static bool dg_char_active(char character)
{
    return tui_char_clicked(character) || tui_char_repeated(character);
}

void dg_terminal_read_input(DgInputFrame *input)
{
    if (input == NULL) {
        return;
    }
    memset(input, 0, sizeof(*input));
    input->requested_page = -1;

    input->quit = tui_char_clicked('q') || tui_key_clicked(TUI_KEY_ESCAPE);
    for (int i = 0; i < DG_PAGE_SLOT_COUNT; ++i) {
        if (tui_char_clicked((char)('1' + i))) {
            input->requested_page = i;
        }
    }

    input->move_x = (dg_key_active(TUI_KEY_RIGHT) || dg_char_active('d')) -
        (dg_key_active(TUI_KEY_LEFT) || dg_char_active('a'));
    input->move_y = (dg_key_active(TUI_KEY_DOWN) || dg_char_active('s')) -
        (dg_key_active(TUI_KEY_UP) || dg_char_active('w'));
    input->draw = tui_key_clicked(TUI_KEY_SPACE) || tui_key_clicked(TUI_KEY_ENTER);
    input->clear = tui_char_clicked('c');
    input->next_brush = tui_char_clicked('p');
    input->connect = tui_char_clicked('c');
    input->create_room = tui_char_clicked('n');
    input->ready = tui_char_clicked('r');
    input->start = tui_char_clicked('t');
    input->guess = tui_char_clicked('g');
}

TgResult dg_terminal_present(const DgSurface *surface)
{
    if (surface == NULL || surface->cells == NULL || surface->width != tui_width() ||
        surface->height != tui_height()) {
        return TG_ERR_INVALID;
    }

    TuiCell *output = tui_get_buffer();
    size_t count = (size_t)surface->width * surface->height;
    for (size_t i = 0u; i < count; ++i) {
        const DgRenderCell *source = &surface->cells[i];
        TuiCell *destination = &output[i];
        memset(destination, 0, sizeof(*destination));
        memcpy(destination->ch, source->glyph, sizeof(destination->ch));
        destination->width = source->width;
        destination->fg = source->foreground;
        destination->bg = source->background;
        destination->style = source->style;
    }
    return tui_present();
}
