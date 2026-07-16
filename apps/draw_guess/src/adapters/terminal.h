#ifndef DRAW_GUESS_ADAPTERS_TERMINAL_H
#define DRAW_GUESS_ADAPTERS_TERMINAL_H

#include "client/page.h"

void dg_terminal_read_input(DgInputFrame *input);
TgResult dg_terminal_present(const DgSurface *surface);

#endif
