#ifndef DRAW_ROOM_ROOM_H
#define DRAW_ROOM_ROOM_H

#include <draw_game/game.h>
#include <draw_protocol/model.h>

#define DG_ROOM_EFFECT_MAX 8u

/* Fixed canvas size for relay-mode drawing submissions (UC8). Guess mode's
 * canvas size stays configurable via DgRoomConfig, matching today's behavior. */
#define DG_ROOM_RELAY_CANVAS_WIDTH 48u
#define DG_ROOM_RELAY_CANVAS_HEIGHT 16u

typedef struct DgRoomConfig {
    uint32_t min_players;
    uint32_t max_players;
    bool is_public;
    char room_name[64];
    DgRoomMode mode;
    DgGameRule rule;
    /* guess-mode-only fields, ignored when mode == DG_ROOM_MODE_RELAY */
    uint16_t canvas_width;
    uint16_t canvas_height;
    char allowed_glyphs[64];
    char prompt[64];
} DgRoomConfig;

typedef enum DgRoomEventType {
    DG_ROOM_EVENT_PLAYER_JOIN = 0,
    DG_ROOM_EVENT_START_REQUEST,
    DG_ROOM_EVENT_SUBMIT_PROMPT,
    DG_ROOM_EVENT_SUBMIT_DRAWING,
    DG_ROOM_EVENT_DRAW_OPERATION,
    DG_ROOM_EVENT_GUESS_SUBMITTED,
    DG_ROOM_EVENT_ROUND_TIMEOUT,
    DG_ROOM_EVENT_LEAVE,
    DG_ROOM_EVENT_CONFIGURE,
    DG_ROOM_EVENT_KICK_PLAYER,
    DG_ROOM_EVENT_END_GAME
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
        char prompt_text[DG_GAME_PROMPT_TEXT_MAX];
        DgDrawOperation draw;
        char guess[64];
        DgRoomConfig new_config;
        uint64_t kick_target_id;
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
    /* Usually equal to participant_id (the actor and the affected participant
     * are the same person for every event except kick). Server-side routing
     * uses this -- not participant_id -- to decide which live connection's
     * request_id gets echoed back, since for a kick participant_id names the
     * removed target, not the kicker. */
    uint64_t actor_participant_id;
    uint64_t request_id;
    uint64_t room_seq;
    DgRoomPhase phase;
    uint32_t round;
    uint64_t canvas_revision;
    bool has_connection_change;
    bool participant_connected;
    bool removed_player;
    /* only meaningful alongside has_connection_change && participant_connected
     * && !removed_player (i.e. a brand-new join): the wire delta can't carry
     * a full DgParticipantView, so this is what lets a peer's client append
     * the new participant to its local roster instead of only learning
     * about them on next full snapshot. */
    char participant_display_name[32];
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
    char code[8];
    DgRoomConfig config;
    DgRoomParticipant participants[DG_ROOM_PLAYER_MAX];
    uint8_t participant_count;
    uint64_t next_participant_id;
    uint64_t owner_participant_id;
    DgRoomPhase phase;

    /* relay mode */
    bool has_session;
    DgGameSession session;

    /* guess mode (legacy skribbl-style side mode) */
    uint64_t drawer_participant_id;
    DgCanvas canvas;

    uint64_t next_event_seq;
} DgRoom;

TgResult dg_room_init(
    DgRoom *room,
    uint64_t room_id,
    const DgRoomConfig *config
);
void dg_room_destroy(DgRoom *room);

TgResult dg_room_apply_event(
    DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
);
TgResult dg_room_build_snapshot(const DgRoom *room, DgRoomSnapshot *snapshot);

#endif
