#include <assert.h>
#include <string.h>

#include <draw_canvas/canvas.h>

int main(void)
{
    DgCanvas canvas = {0};
    assert(dg_canvas_init(&canvas, 4u, 3u) == TG_OK);

    DgDrawOperation operation;
    memset(&operation, 0, sizeof(operation));
    operation.client_operation_id = 1u;
    operation.expected_canvas_revision = 0u;
    operation.patch_count = 2u;
    operation.patches[0] = (DgDrawPatch){1u, 1u, {'#', 2u}};
    operation.patches[1] = (DgDrawPatch){2u, 1u, {'.', 3u}};
    assert(dg_canvas_apply_operation(&canvas, &operation, " #.") == DG_DRAW_ACCEPTED);
    assert(canvas.revision == 1u);

    operation.expected_canvas_revision = canvas.revision;
    operation.patches[1].x = 8u;
    assert(dg_canvas_apply_operation(&canvas, &operation, " #.") == DG_DRAW_REJECT_BOUNDS);
    assert(canvas.revision == 1u);
    assert(dg_canvas_cell(&canvas, 1u, 1u)->glyph == '#');

    dg_canvas_destroy(&canvas);
    return 0;
}
