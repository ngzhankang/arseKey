#ifndef DRAW_ROOM_ROOM_H
#define DRAW_ROOM_ROOM_H

#include <draw_protocol/model.h>

#define DG_ROOM_EFFECT_MAX 8u

typedef struct DgRoomRules {
    uint16_t canvas_width;
    uint16_t canvas_height;
    uint8_t min_players;
    uint8_t max_players;
    char allowed_glyphs[64];
    char prompt[64];
} DgRoomRules;

typedef enum DgRoomEventType {
    DG_ROOM_EVENT_PLAYER_JOIN = 0,
    DG_ROOM_EVENT_PLAYER_READY,
    DG_ROOM_EVENT_START_REQUEST,
    DG_ROOM_EVENT_DRAW_OPERATION,
    DG_ROOM_EVENT_GUESS_SUBMITTED,
    DG_ROOM_EVENT_PHASE_TIMEOUT,
    DG_ROOM_EVENT_PLAYER_LEAVE
} DgRoomEventType;

typedef struct DgRoomEvent {
    DgRoomEventType type;
    uint64_t participant_id;
    uint64_t client_request_id;
    union {
        struct {
            uint64_t account_id;
            char display_name[32];
        } join;
        bool ready;
        DgDrawOperation draw;
        char guess[64];
    } data;
} DgRoomEvent;

typedef enum DgRoomEffectType {
    DG_ROOM_EFFECT_BROADCAST = 0,
    DG_ROOM_EFFECT_SEND_SNAPSHOT,
    DG_ROOM_EFFECT_REJECT,
    DG_ROOM_EFFECT_UPDATE_DIRECTORY,
    DG_ROOM_EFFECT_PERSIST_MATCH
} DgRoomEffectType;

typedef struct DgRoomEffect {
    DgRoomEffectType type;
    uint64_t participant_id;
    uint64_t request_id;
    uint64_t room_seq;
    DgRoomPhase phase;
    uint64_t canvas_revision;
    bool has_ready_change;
    bool participant_ready;
    bool has_connection_change;
    bool participant_connected;
    bool clear_canvas;
    bool has_draw;
    DgDrawOperation draw;
    char description[96];
} DgRoomEffect;

typedef struct DgRoomEffectList {
    size_t count;
    DgRoomEffect items[DG_ROOM_EFFECT_MAX];
} DgRoomEffectList;

typedef struct DgRoomParticipant {
    DgParticipantView view;
    bool guessed_current_prompt;
} DgRoomParticipant;

typedef struct DgRoom {
    uint64_t room_id;
    char room_name[64];
    DgRoomPhase phase;
    DgRoomRules rules;
    DgRoomParticipant participants[DG_ROOM_PLAYER_MAX];
    uint8_t participant_count;
    uint64_t next_participant_id;
    uint64_t owner_participant_id;
    uint64_t drawer_participant_id;
    uint64_t next_event_seq;
    DgCanvas canvas;
} DgRoom;

TgResult dg_room_init(
    DgRoom *room,
    uint64_t room_id,
    const char *room_name,
    const DgRoomRules *rules
);
void dg_room_destroy(DgRoom *room);

TgResult dg_room_apply_event(
    DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
);
TgResult dg_room_build_snapshot(const DgRoom *room, DgRoomSnapshot *snapshot);

#endif
