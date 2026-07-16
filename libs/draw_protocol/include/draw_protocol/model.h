#ifndef DRAW_PROTOCOL_MODEL_H
#define DRAW_PROTOCOL_MODEL_H

#include <draw_canvas/canvas.h>

#define DG_ROOM_PLAYER_MAX 16u

typedef enum DgRoomPhase {
    DG_ROOM_NONE = 0,
    DG_ROOM_WAITING,
    DG_ROOM_COUNTDOWN,
    DG_ROOM_DRAWING,
    DG_ROOM_ROUND_RESULT,
    DG_ROOM_MATCH_RESULT,
    DG_ROOM_CLOSING
} DgRoomPhase;

typedef struct DgParticipantView {
    uint64_t participant_id;
    uint64_t account_id;
    char display_name[32];
    uint32_t score;
    bool ready;
    bool connected;
} DgParticipantView;

typedef struct DgRoomSnapshot {
    uint64_t room_id;
    char room_name[64];
    DgRoomPhase phase;
    uint64_t room_seq;
    uint64_t self_participant_id;
    uint64_t owner_participant_id;
    uint64_t drawer_participant_id;
    uint8_t participant_count;
    DgParticipantView participants[DG_ROOM_PLAYER_MAX];
    DgCanvas canvas;
} DgRoomSnapshot;

typedef struct DgRoomDelta {
    uint64_t room_id;
    uint64_t room_seq;
    DgRoomPhase phase;
    uint64_t owner_participant_id;
    uint64_t drawer_participant_id;
    uint64_t canvas_revision;
    uint64_t participant_id;
    bool has_ready_change;
    bool participant_ready;
    bool has_connection_change;
    bool participant_connected;
    bool clear_canvas;
    bool has_draw;
    DgDrawOperation draw;
    char description[96];
} DgRoomDelta;

void dg_room_snapshot_destroy(DgRoomSnapshot *snapshot);
const char *dg_room_phase_string(DgRoomPhase phase);

#endif
