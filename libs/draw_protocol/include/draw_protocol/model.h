#ifndef DRAW_PROTOCOL_MODEL_H
#define DRAW_PROTOCOL_MODEL_H

#include <draw_canvas/canvas.h>

#define DG_ROOM_PLAYER_MAX 16u

typedef enum DgRoomMode {
    DG_ROOM_MODE_RELAY = 0,
    DG_ROOM_MODE_GUESS
} DgRoomMode;

typedef enum DgRoomPhase {
    DG_ROOM_NONE = 0,
    DG_ROOM_WAITING,
    DG_ROOM_PROMPT_ROUND,
    DG_ROOM_DRAWING_ROUND,
    DG_ROOM_GALLERY,
    DG_ROOM_GUESS_DRAWING,
    DG_ROOM_GUESS_ROUND_RESULT,
    DG_ROOM_CLOSING
} DgRoomPhase;

typedef struct DgParticipantView {
    uint64_t participant_id;
    uint64_t account_id;
    char display_name[32];
    uint32_t score;
    bool connected;
} DgParticipantView;

/*
 * Wire-facing mirror of draw_game's DgSubmissionType. Kept as a separate type
 * (rather than shared) because draw_protocol must not depend on draw_game --
 * draw_room depends on both and converts between the two at the boundary.
 */
typedef enum DgWireSubmissionType {
    DG_WIRE_SUBMISSION_PROMPT = 0,
    DG_WIRE_SUBMISSION_DRAWING
} DgWireSubmissionType;

typedef struct DgSubmissionView {
    DgWireSubmissionType type;
    uint64_t owner_participant_id;
    bool is_blank;
    char prompt_text[128];
    DgCanvas drawing;
} DgSubmissionView;

typedef struct DgThreadView {
    DgSubmissionView submissions[DG_ROOM_PLAYER_MAX];
    uint8_t submission_count;
} DgThreadView;

typedef struct DgRoomSnapshot {
    uint64_t room_id;
    char room_name[64];
    char code[8];
    DgRoomMode mode;
    DgRoomPhase phase;
    uint64_t room_seq;
    uint32_t round;
    uint32_t total_rounds;
    uint64_t self_participant_id;
    uint64_t owner_participant_id;
    uint64_t drawer_participant_id;
    uint8_t participant_count;
    DgParticipantView participants[DG_ROOM_PLAYER_MAX];
    DgCanvas canvas;
    bool has_priming_submission;
    DgSubmissionView priming_submission;
    uint8_t thread_count;
    DgThreadView threads[DG_ROOM_PLAYER_MAX];
} DgRoomSnapshot;

typedef struct DgRoomDelta {
    uint64_t room_id;
    uint64_t room_seq;
    DgRoomPhase phase;
    uint32_t round;
    uint64_t owner_participant_id;
    uint64_t drawer_participant_id;
    uint64_t canvas_revision;
    uint64_t participant_id;
    bool has_connection_change;
    bool participant_connected;
    bool participant_removed;
    char participant_display_name[32];
    bool clear_canvas;
    bool has_draw;
    DgDrawOperation draw;
    char description[96];
} DgRoomDelta;

void dg_room_snapshot_destroy(DgRoomSnapshot *snapshot);
const char *dg_room_phase_string(DgRoomPhase phase);

#endif
