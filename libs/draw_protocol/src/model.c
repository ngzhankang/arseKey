#include <draw_protocol/model.h>

#include <string.h>

static void dg_submission_view_destroy(DgSubmissionView *view)
{
    if (view->type == DG_WIRE_SUBMISSION_DRAWING) {
        dg_canvas_destroy(&view->drawing);
    }
}

void dg_room_snapshot_destroy(DgRoomSnapshot *snapshot)
{
    if (snapshot == NULL) {
        return;
    }
    dg_canvas_destroy(&snapshot->canvas);
    if (snapshot->has_priming_submission) {
        dg_submission_view_destroy(&snapshot->priming_submission);
    }
    for (uint8_t t = 0u; t < snapshot->thread_count; ++t) {
        DgThreadView *thread = &snapshot->threads[t];
        for (uint8_t s = 0u; s < thread->submission_count; ++s) {
            dg_submission_view_destroy(&thread->submissions[s]);
        }
    }
    memset(snapshot, 0, sizeof(*snapshot));
}

const char *dg_room_phase_string(DgRoomPhase phase)
{
    switch (phase) {
    case DG_ROOM_NONE:
        return "none";
    case DG_ROOM_WAITING:
        return "waiting";
    case DG_ROOM_PROMPT_ROUND:
        return "prompt round";
    case DG_ROOM_DRAWING_ROUND:
        return "drawing round";
    case DG_ROOM_GALLERY:
        return "gallery";
    case DG_ROOM_GUESS_DRAWING:
        return "drawing";
    case DG_ROOM_GUESS_ROUND_RESULT:
        return "round result";
    case DG_ROOM_CLOSING:
        return "closing";
    default:
        return "unknown";
    }
}
