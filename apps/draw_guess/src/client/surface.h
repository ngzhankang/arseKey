#ifndef DRAW_GUESS_CLIENT_SURFACE_H
#define DRAW_GUESS_CLIENT_SURFACE_H

#include <tg/base.h>

typedef struct DgRenderCell {
    char glyph[8];
    uint8_t width;
    uint32_t foreground;
    uint32_t background;
    uint16_t style;
    bool transparent;
} DgRenderCell;

typedef struct DgSurface {
    uint16_t width;
    uint16_t height;
    DgRenderCell *cells;
} DgSurface;

TgResult dg_surface_init(DgSurface *surface, uint16_t width, uint16_t height);
void dg_surface_destroy(DgSurface *surface);
void dg_surface_clear(DgSurface *surface, uint32_t foreground, uint32_t background);
void dg_surface_clear_transparent(DgSurface *surface);

void dg_surface_put_cell(
    DgSurface *surface,
    int x,
    int y,
    char glyph,
    uint32_t foreground,
    uint32_t background,
    uint16_t style
);
void dg_surface_put_text(
    DgSurface *surface,
    int x,
    int y,
    const char *text,
    uint32_t foreground,
    uint32_t background,
    uint16_t style
);
void dg_surface_box(
    DgSurface *surface,
    TgRecti rect,
    uint32_t foreground,
    uint32_t background
);
void dg_surface_blit(DgSurface *destination, const DgSurface *source, int x, int y);

#endif
