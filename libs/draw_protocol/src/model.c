#include <draw_protocol/model.h>

#include <string.h>

void dg_room_snapshot_destroy(DgRoomSnapshot *snapshot)
{
    if (snapshot == NULL) {
        return;
    }
    dg_canvas_destroy(&snapshot->canvas);
    memset(snapshot, 0, sizeof(*snapshot));
}

const char *dg_room_phase_string(DgRoomPhase phase)
{
    switch (phase) {
    case DG_ROOM_NONE:
        return "none";
    case DG_ROOM_WAITING:
        return "waiting";
    case DG_ROOM_COUNTDOWN:
        return "countdown";
    case DG_ROOM_DRAWING:
        return "drawing";
    case DG_ROOM_ROUND_RESULT:
        return "round result";
    case DG_ROOM_MATCH_RESULT:
        return "match result";
    case DG_ROOM_CLOSING:
        return "closing";
    default:
        return "unknown";
    }
}
