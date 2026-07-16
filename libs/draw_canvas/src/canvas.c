#include <draw_canvas/canvas.h>

#include <stdlib.h>
#include <string.h>

static bool dg_canvas_dimensions_valid(uint16_t width, uint16_t height, size_t *out_count)
{
    if (width == 0u || height == 0u) {
        return false;
    }

    size_t count = (size_t)width * (size_t)height;
    if (count > SIZE_MAX / sizeof(DgCanvasCell)) {
        return false;
    }

    *out_count = count;
    return true;
}

static DgCanvasCell dg_blank_cell(void)
{
    return (DgCanvasCell){' ', 7u};
}

static bool dg_glyph_allowed(char glyph, const char *allowed_glyphs)
{
    if (allowed_glyphs == NULL || allowed_glyphs[0] == '\0') {
        return glyph >= 0x20 && glyph <= 0x7e;
    }
    return strchr(allowed_glyphs, glyph) != NULL;
}

TgResult dg_canvas_init(DgCanvas *canvas, uint16_t width, uint16_t height)
{
    if (canvas == NULL) {
        return TG_ERR_INVALID;
    }

    size_t count = 0u;
    if (!dg_canvas_dimensions_valid(width, height, &count)) {
        return TG_ERR_INVALID;
    }

    DgCanvasCell *cells = calloc(count, sizeof(*cells));
    if (cells == NULL) {
        return TG_ERR_NOMEM;
    }

    memset(canvas, 0, sizeof(*canvas));
    canvas->width = width;
    canvas->height = height;
    canvas->cells = cells;

    DgCanvasCell blank = dg_blank_cell();
    for (size_t i = 0u; i < count; ++i) {
        canvas->cells[i] = blank;
    }
    return TG_OK;
}

void dg_canvas_destroy(DgCanvas *canvas)
{
    if (canvas == NULL) {
        return;
    }
    free(canvas->cells);
    memset(canvas, 0, sizeof(*canvas));
}

TgResult dg_canvas_clone(DgCanvas *destination, const DgCanvas *source)
{
    if (destination == NULL || source == NULL || source->cells == NULL) {
        return TG_ERR_INVALID;
    }

    DgCanvas clone;
    TgResult result = dg_canvas_init(&clone, source->width, source->height);
    if (result != TG_OK) {
        return result;
    }

    size_t count = (size_t)source->width * (size_t)source->height;
    memcpy(clone.cells, source->cells, count * sizeof(*clone.cells));
    clone.revision = source->revision;

    dg_canvas_destroy(destination);
    *destination = clone;
    return TG_OK;
}

void dg_canvas_clear(DgCanvas *canvas)
{
    if (canvas == NULL || canvas->cells == NULL) {
        return;
    }

    size_t count = (size_t)canvas->width * (size_t)canvas->height;
    DgCanvasCell blank = dg_blank_cell();
    for (size_t i = 0u; i < count; ++i) {
        canvas->cells[i] = blank;
    }
    ++canvas->revision;
}

const DgCanvasCell *dg_canvas_cell(const DgCanvas *canvas, uint16_t x, uint16_t y)
{
    if (canvas == NULL || canvas->cells == NULL || x >= canvas->width || y >= canvas->height) {
        return NULL;
    }
    return &canvas->cells[(size_t)y * canvas->width + x];
}

TgResult dg_canvas_set(DgCanvas *canvas, uint16_t x, uint16_t y, DgCanvasCell cell)
{
    if (canvas == NULL || canvas->cells == NULL || x >= canvas->width || y >= canvas->height) {
        return TG_ERR_INVALID;
    }

    canvas->cells[(size_t)y * canvas->width + x] = cell;
    ++canvas->revision;
    return TG_OK;
}

DgDrawRejectReason dg_canvas_apply_operation(
    DgCanvas *canvas,
    const DgDrawOperation *operation,
    const char *allowed_glyphs
)
{
    if (canvas == NULL || canvas->cells == NULL || operation == NULL || operation->patch_count == 0u) {
        return DG_DRAW_REJECT_EMPTY;
    }
    if (operation->patch_count > DG_DRAW_PATCH_MAX) {
        return DG_DRAW_REJECT_TOO_LARGE;
    }
    if (operation->expected_canvas_revision != canvas->revision) {
        return DG_DRAW_REJECT_REVISION;
    }

    for (uint16_t i = 0u; i < operation->patch_count; ++i) {
        const DgDrawPatch *patch = &operation->patches[i];
        if (patch->x >= canvas->width || patch->y >= canvas->height) {
            return DG_DRAW_REJECT_BOUNDS;
        }
        if (!dg_glyph_allowed(patch->cell.glyph, allowed_glyphs)) {
            return DG_DRAW_REJECT_GLYPH;
        }
    }

    for (uint16_t i = 0u; i < operation->patch_count; ++i) {
        const DgDrawPatch *patch = &operation->patches[i];
        canvas->cells[(size_t)patch->y * canvas->width + patch->x] = patch->cell;
    }
    ++canvas->revision;
    return DG_DRAW_ACCEPTED;
}

const char *dg_draw_reject_reason_string(DgDrawRejectReason reason)
{
    switch (reason) {
    case DG_DRAW_ACCEPTED:
        return "accepted";
    case DG_DRAW_REJECT_EMPTY:
        return "empty operation";
    case DG_DRAW_REJECT_TOO_LARGE:
        return "too many patches";
    case DG_DRAW_REJECT_REVISION:
        return "canvas revision mismatch";
    case DG_DRAW_REJECT_BOUNDS:
        return "patch outside canvas";
    case DG_DRAW_REJECT_GLYPH:
        return "glyph rejected by ruleset";
    default:
        return "unknown draw rejection";
    }
}
