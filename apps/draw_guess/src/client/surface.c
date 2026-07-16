#include "client/surface.h"

#include <stdlib.h>
#include <string.h>

static DgRenderCell dg_render_cell(
    char glyph,
    uint32_t foreground,
    uint32_t background,
    uint16_t style,
    bool transparent
)
{
    DgRenderCell cell;
    memset(&cell, 0, sizeof(cell));
    cell.glyph[0] = glyph;
    cell.width = 1u;
    cell.foreground = foreground;
    cell.background = background;
    cell.style = style;
    cell.transparent = transparent;
    return cell;
}

TgResult dg_surface_init(DgSurface *surface, uint16_t width, uint16_t height)
{
    if (surface == NULL || width == 0u || height == 0u) {
        return TG_ERR_INVALID;
    }

    size_t count = (size_t)width * height;
    if (count > SIZE_MAX / sizeof(DgRenderCell)) {
        return TG_ERR_INVALID;
    }

    DgRenderCell *cells = calloc(count, sizeof(*cells));
    if (cells == NULL) {
        return TG_ERR_NOMEM;
    }
    memset(surface, 0, sizeof(*surface));
    surface->width = width;
    surface->height = height;
    surface->cells = cells;
    dg_surface_clear_transparent(surface);
    return TG_OK;
}

void dg_surface_destroy(DgSurface *surface)
{
    if (surface == NULL) {
        return;
    }
    free(surface->cells);
    memset(surface, 0, sizeof(*surface));
}

void dg_surface_clear(DgSurface *surface, uint32_t foreground, uint32_t background)
{
    if (surface == NULL || surface->cells == NULL) {
        return;
    }
    size_t count = (size_t)surface->width * surface->height;
    DgRenderCell blank = dg_render_cell(' ', foreground, background, 0u, false);
    for (size_t i = 0u; i < count; ++i) {
        surface->cells[i] = blank;
    }
}

void dg_surface_clear_transparent(DgSurface *surface)
{
    if (surface == NULL || surface->cells == NULL) {
        return;
    }
    size_t count = (size_t)surface->width * surface->height;
    DgRenderCell blank = dg_render_cell(' ', 0u, 0u, 0u, true);
    for (size_t i = 0u; i < count; ++i) {
        surface->cells[i] = blank;
    }
}

void dg_surface_put_cell(
    DgSurface *surface,
    int x,
    int y,
    char glyph,
    uint32_t foreground,
    uint32_t background,
    uint16_t style
)
{
    if (surface == NULL || surface->cells == NULL || x < 0 || y < 0 ||
        x >= surface->width || y >= surface->height) {
        return;
    }
    surface->cells[(size_t)y * surface->width + (size_t)x] =
        dg_render_cell(glyph, foreground, background, style, false);
}

void dg_surface_put_text(
    DgSurface *surface,
    int x,
    int y,
    const char *text,
    uint32_t foreground,
    uint32_t background,
    uint16_t style
)
{
    if (text == NULL) {
        return;
    }
    for (size_t i = 0u; text[i] != '\0'; ++i) {
        dg_surface_put_cell(surface, x + (int)i, y, text[i], foreground, background, style);
    }
}

void dg_surface_box(
    DgSurface *surface,
    TgRecti rect,
    uint32_t foreground,
    uint32_t background
)
{
    if (rect.w < 2 || rect.h < 2) {
        return;
    }
    for (int y = rect.y; y < rect.y + rect.h; ++y) {
        for (int x = rect.x; x < rect.x + rect.w; ++x) {
            dg_surface_put_cell(surface, x, y, ' ', foreground, background, 0u);
        }
    }
    for (int x = rect.x + 1; x < rect.x + rect.w - 1; ++x) {
        dg_surface_put_cell(surface, x, rect.y, '-', foreground, background, 0u);
        dg_surface_put_cell(surface, x, rect.y + rect.h - 1, '-', foreground, background, 0u);
    }
    for (int y = rect.y + 1; y < rect.y + rect.h - 1; ++y) {
        dg_surface_put_cell(surface, rect.x, y, '|', foreground, background, 0u);
        dg_surface_put_cell(surface, rect.x + rect.w - 1, y, '|', foreground, background, 0u);
    }
    dg_surface_put_cell(surface, rect.x, rect.y, '+', foreground, background, 0u);
    dg_surface_put_cell(surface, rect.x + rect.w - 1, rect.y, '+', foreground, background, 0u);
    dg_surface_put_cell(surface, rect.x, rect.y + rect.h - 1, '+', foreground, background, 0u);
    dg_surface_put_cell(
        surface,
        rect.x + rect.w - 1,
        rect.y + rect.h - 1,
        '+',
        foreground,
        background,
        0u
    );
}

void dg_surface_blit(DgSurface *destination, const DgSurface *source, int x, int y)
{
    if (destination == NULL || source == NULL || destination->cells == NULL || source->cells == NULL) {
        return;
    }
    for (uint16_t source_y = 0u; source_y < source->height; ++source_y) {
        int destination_y = y + source_y;
        if (destination_y < 0 || destination_y >= destination->height) {
            continue;
        }
        for (uint16_t source_x = 0u; source_x < source->width; ++source_x) {
            int destination_x = x + source_x;
            if (destination_x < 0 || destination_x >= destination->width) {
                continue;
            }
            const DgRenderCell *cell = &source->cells[(size_t)source_y * source->width + source_x];
            if (!cell->transparent) {
                destination->cells[(size_t)destination_y * destination->width + (size_t)destination_x] = *cell;
            }
        }
    }
}
