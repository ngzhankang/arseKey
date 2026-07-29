#ifndef DRAW_GUESS_ADAPTERS_TUI_BACKEND_H
#define DRAW_GUESS_ADAPTERS_TUI_BACKEND_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/*
 * third_party/corestack's <tui.h> defines its own TgResult/TgVec2i/etc.
 * inline instead of including our include/tg/base.h, so any file that also
 * pulls in draw_protocol/draw_canvas headers would collide on duplicate
 * enum/struct tags. This adapter is the only place allowed to include
 * <tui.h>, so the rest of the app only ever sees our own tg/ types.
 */

typedef enum DgTuiKey {
    DG_TUIB_KEY_ESCAPE = 0,
    DG_TUIB_KEY_UP,
    DG_TUIB_KEY_DOWN,
    DG_TUIB_KEY_LEFT,
    DG_TUIB_KEY_RIGHT,
    DG_TUIB_KEY_SPACE,
    DG_TUIB_KEY_ENTER
} DgTuiKey;

typedef struct DgTuiCell {
    char ch[8];
    uint8_t width;
    uint32_t fg;
    uint32_t bg;
    uint16_t style;
} DgTuiCell;

int dg_tuib_init(int width, int height);
void dg_tuib_shutdown(void);
int dg_tuib_width(void);
int dg_tuib_height(void);

bool dg_tuib_key_clicked(DgTuiKey key);
bool dg_tuib_key_active(DgTuiKey key);
bool dg_tuib_char_clicked(char character);
bool dg_tuib_char_active(char character);

int dg_tuib_present(const DgTuiCell *cells, size_t count, int width, int height);

#endif
