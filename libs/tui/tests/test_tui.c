#include <assert.h>

#include <tui/tui.h>

int main(void)
{
    assert(tui_width() == 0);
    assert(tui_height() == 0);
    assert(tui_size().w == 0);
    assert(tui_size().h == 0);
    assert(tui_get_buffer() == NULL);

    assert(!tui_key_down(TUI_KEY_ESCAPE));
    assert(!tui_key_clicked(TUI_KEY_ESCAPE));
    assert(!tui_key_repeated(TUI_KEY_ESCAPE));
    assert(tui_key_count(TUI_KEY_ESCAPE) == 0);

    assert(!tui_char_down('a'));
    assert(!tui_char_clicked('a'));
    assert(!tui_char_repeated('a'));
    assert(tui_char_count('a') == 0);

    assert(tui_init((TgSizei){0, 10}) == TG_ERR_INVALID);
    assert(tui_init((TgSizei){10, 0}) == TG_ERR_INVALID);

    tui_shutdown();
    return 0;
}
