#include "adapters/terminal.h"

#include <stdlib.h>
#include <string.h>

#include "adapters/tui_backend.h"

void dg_terminal_read_input(DgInputFrame *input)
{
    if (input == NULL) {
        return;
    }
    memset(input, 0, sizeof(*input));
    input->requested_page = -1;

    input->quit = dg_tuib_char_clicked('q') || dg_tuib_key_clicked(DG_TUIB_KEY_ESCAPE);
    for (int i = 0; i < DG_PAGE_SLOT_COUNT; ++i) {
        if (dg_tuib_char_clicked((char)('1' + i))) {
            input->requested_page = i;
        }
    }

    input->move_x = (dg_tuib_key_active(DG_TUIB_KEY_RIGHT) || dg_tuib_char_active('d')) -
        (dg_tuib_key_active(DG_TUIB_KEY_LEFT) || dg_tuib_char_active('a'));
    input->move_y = (dg_tuib_key_active(DG_TUIB_KEY_DOWN) || dg_tuib_char_active('s')) -
        (dg_tuib_key_active(DG_TUIB_KEY_UP) || dg_tuib_char_active('w'));
    input->draw = dg_tuib_key_clicked(DG_TUIB_KEY_SPACE) || dg_tuib_key_clicked(DG_TUIB_KEY_ENTER);
    input->clear = dg_tuib_char_clicked('c');
    input->next_brush = dg_tuib_char_clicked('p');
    input->connect = dg_tuib_char_clicked('c');
    input->create_room = dg_tuib_char_clicked('n');
    input->list_rooms = dg_tuib_char_clicked('l');
    input->join_room = dg_tuib_char_clicked('j');
    input->start = dg_tuib_char_clicked('t');
    input->guess = dg_tuib_char_clicked('g');
    input->toggle_visibility = dg_tuib_char_clicked('v');
    input->max_players_delta = dg_tuib_char_clicked('=') - dg_tuib_char_clicked('-');
    input->configure_submit = dg_tuib_char_clicked('f');
    input->kick_cycle = dg_tuib_char_clicked('.') - dg_tuib_char_clicked(',');
    input->kick = dg_tuib_char_clicked('k');
    input->leave_room = dg_tuib_char_clicked('x');
    input->end_game = dg_tuib_char_clicked('e');
}

TgResult dg_terminal_present(const DgSurface *surface)
{
    if (surface == NULL || surface->cells == NULL) {
        return TG_ERR_INVALID;
    }

    size_t count = (size_t)surface->width * surface->height;
    DgTuiCell *cells = malloc(count * sizeof(*cells));
    if (cells == NULL) {
        return TG_ERR_NOMEM;
    }

    for (size_t i = 0u; i < count; ++i) {
        const DgRenderCell *source = &surface->cells[i];
        memset(&cells[i], 0, sizeof(cells[i]));
        memcpy(cells[i].ch, source->glyph, sizeof(cells[i].ch));
        cells[i].width = source->width;
        cells[i].fg = source->foreground;
        cells[i].bg = source->background;
        cells[i].style = source->style;
    }

    int status = dg_tuib_present(cells, count, surface->width, surface->height);
    free(cells);
    return status == 0 ? TG_OK : TG_ERR_INVALID;
}
