#ifndef DRAW_CANVAS_CANVAS_H
#define DRAW_CANVAS_CANVAS_H

#include <tg/base.h>

#define DG_DRAW_PATCH_MAX 64u

typedef struct DgCanvasCell {
    char glyph;
    uint8_t color;
} DgCanvasCell;

typedef struct DgCanvas {
    uint16_t width;
    uint16_t height;
    DgCanvasCell *cells;
    uint64_t revision;
} DgCanvas;

typedef struct DgDrawPatch {
    uint16_t x;
    uint16_t y;
    DgCanvasCell cell;
} DgDrawPatch;

typedef struct DgDrawOperation {
    uint64_t client_operation_id;
    uint64_t expected_canvas_revision;
    uint16_t patch_count;
    DgDrawPatch patches[DG_DRAW_PATCH_MAX];
} DgDrawOperation;

typedef enum DgDrawRejectReason {
    DG_DRAW_ACCEPTED = 0,
    DG_DRAW_REJECT_EMPTY,
    DG_DRAW_REJECT_TOO_LARGE,
    DG_DRAW_REJECT_REVISION,
    DG_DRAW_REJECT_BOUNDS,
    DG_DRAW_REJECT_GLYPH
} DgDrawRejectReason;

TgResult dg_canvas_init(DgCanvas *canvas, uint16_t width, uint16_t height);
void dg_canvas_destroy(DgCanvas *canvas);
TgResult dg_canvas_clone(DgCanvas *destination, const DgCanvas *source);
void dg_canvas_clear(DgCanvas *canvas);

const DgCanvasCell *dg_canvas_cell(const DgCanvas *canvas, uint16_t x, uint16_t y);
TgResult dg_canvas_set(DgCanvas *canvas, uint16_t x, uint16_t y, DgCanvasCell cell);

DgDrawRejectReason dg_canvas_apply_operation(
    DgCanvas *canvas,
    const DgDrawOperation *operation,
    const char *allowed_glyphs
);

const char *dg_draw_reject_reason_string(DgDrawRejectReason reason);

#endif
