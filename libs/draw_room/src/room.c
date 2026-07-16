#include <draw_room/room.h>

#include <stdio.h>
#include <string.h>

static void dg_copy_string(char *destination, size_t capacity, const char *source)
{
    if (capacity == 0u) {
        return;
    }
    snprintf(destination, capacity, "%s", source != NULL ? source : "");
}

static DgRoomParticipant *dg_room_find_participant(DgRoom *room, uint64_t participant_id)
{
    for (uint8_t i = 0u; i < room->participant_count; ++i) {
        if (room->participants[i].view.participant_id == participant_id) {
            return &room->participants[i];
        }
    }
    return NULL;
}

static DgRoomEffect *dg_room_add_effect(DgRoomEffectList *effects, DgRoomEffectType type)
{
    if (effects->count >= DG_ROOM_EFFECT_MAX) {
        return NULL;
    }
    DgRoomEffect *effect = &effects->items[effects->count++];
    memset(effect, 0, sizeof(*effect));
    effect->type = type;
    return effect;
}

static TgResult dg_room_reject(
    const DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects,
    const char *reason
)
{
    DgRoomEffect *effect = dg_room_add_effect(effects, DG_ROOM_EFFECT_REJECT);
    if (effect == NULL) {
        return TG_ERR_NOMEM;
    }
    effect->participant_id = event->participant_id;
    effect->request_id = event->client_request_id;
    effect->room_seq = room->next_event_seq;
    effect->phase = room->phase;
    effect->canvas_revision = room->canvas.revision;
    dg_copy_string(effect->description, sizeof(effect->description), reason);
    return TG_OK;
}

static TgResult dg_room_broadcast(
    DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects,
    const char *description,
    bool clear_canvas,
    const DgDrawOperation *draw
)
{
    DgRoomEffect *effect = dg_room_add_effect(effects, DG_ROOM_EFFECT_BROADCAST);
    if (effect == NULL) {
        return TG_ERR_NOMEM;
    }

    effect->participant_id = event->participant_id;
    effect->request_id = event->client_request_id;
    effect->room_seq = ++room->next_event_seq;
    effect->phase = room->phase;
    effect->canvas_revision = room->canvas.revision;
    effect->clear_canvas = clear_canvas;
    effect->has_draw = draw != NULL;
    if (draw != NULL) {
        effect->draw = *draw;
    }
    dg_copy_string(effect->description, sizeof(effect->description), description);
    return TG_OK;
}

static bool dg_room_all_ready(const DgRoom *room)
{
    if (room->participant_count < room->rules.min_players) {
        return false;
    }
    for (uint8_t i = 0u; i < room->participant_count; ++i) {
        if (!room->participants[i].view.ready) {
            return false;
        }
    }
    return true;
}

static TgResult dg_room_join(
    DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
)
{
    if (room->phase != DG_ROOM_WAITING) {
        return dg_room_reject(room, event, effects, "room has already started");
    }
    if (room->participant_count >= room->rules.max_players) {
        return dg_room_reject(room, event, effects, "room is full");
    }

    DgRoomParticipant *participant = &room->participants[room->participant_count++];
    memset(participant, 0, sizeof(*participant));
    participant->view.participant_id = room->next_participant_id++;
    participant->view.account_id = event->data.join.account_id;
    participant->view.connected = true;
    dg_copy_string(
        participant->view.display_name,
        sizeof(participant->view.display_name),
        event->data.join.display_name
    );

    if (room->owner_participant_id == 0u) {
        room->owner_participant_id = participant->view.participant_id;
    }

    DgRoomEvent assigned = *event;
    assigned.participant_id = participant->view.participant_id;
    return dg_room_broadcast(room, &assigned, effects, "player joined", false, NULL);
}

static TgResult dg_room_ready(
    DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
)
{
    DgRoomParticipant *participant = dg_room_find_participant(room, event->participant_id);
    if (participant == NULL) {
        return dg_room_reject(room, event, effects, "participant not found");
    }
    if (room->phase != DG_ROOM_WAITING) {
        return dg_room_reject(room, event, effects, "ready is only valid while waiting");
    }

    participant->view.ready = event->data.ready;
    TgResult result = dg_room_broadcast(
        room,
        event,
        effects,
        participant->view.ready ? "player ready" : "player not ready",
        false,
        NULL
    );
    if (result == TG_OK) {
        DgRoomEffect *effect = &effects->items[effects->count - 1u];
        effect->has_ready_change = true;
        effect->participant_ready = participant->view.ready;
    }
    return result;
}

static TgResult dg_room_start(
    DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
)
{
    if (event->participant_id != room->owner_participant_id) {
        return dg_room_reject(room, event, effects, "only the owner can start");
    }
    if (room->phase != DG_ROOM_WAITING) {
        return dg_room_reject(room, event, effects, "room is not waiting");
    }
    if (!dg_room_all_ready(room)) {
        return dg_room_reject(room, event, effects, "not all players are ready");
    }

    room->phase = DG_ROOM_DRAWING;
    room->drawer_participant_id = room->owner_participant_id;
    for (uint8_t i = 0u; i < room->participant_count; ++i) {
        room->participants[i].guessed_current_prompt = false;
    }
    dg_canvas_clear(&room->canvas);
    return dg_room_broadcast(room, event, effects, "round started", true, NULL);
}

static TgResult dg_room_draw(
    DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
)
{
    if (room->phase != DG_ROOM_DRAWING) {
        return dg_room_reject(room, event, effects, "drawing is not active");
    }
    if (event->participant_id != room->drawer_participant_id) {
        return dg_room_reject(room, event, effects, "only the drawer may draw");
    }

    DgDrawRejectReason reason = dg_canvas_apply_operation(
        &room->canvas,
        &event->data.draw,
        room->rules.allowed_glyphs
    );
    if (reason != DG_DRAW_ACCEPTED) {
        return dg_room_reject(room, event, effects, dg_draw_reject_reason_string(reason));
    }
    return dg_room_broadcast(room, event, effects, "draw applied", false, &event->data.draw);
}

static TgResult dg_room_guess(
    DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
)
{
    DgRoomParticipant *participant = dg_room_find_participant(room, event->participant_id);
    if (participant == NULL) {
        return dg_room_reject(room, event, effects, "participant not found");
    }
    if (room->phase != DG_ROOM_DRAWING) {
        return dg_room_reject(room, event, effects, "guessing is not active");
    }
    if (event->participant_id == room->drawer_participant_id) {
        return dg_room_reject(room, event, effects, "drawer cannot guess");
    }
    if (strcmp(event->data.guess, room->rules.prompt) != 0) {
        return dg_room_reject(room, event, effects, "incorrect guess");
    }

    participant->guessed_current_prompt = true;
    participant->view.score += 100u;
    room->phase = DG_ROOM_ROUND_RESULT;
    return dg_room_broadcast(room, event, effects, "prompt guessed", false, NULL);
}

TgResult dg_room_init(
    DgRoom *room,
    uint64_t room_id,
    const char *room_name,
    const DgRoomRules *rules
)
{
    if (room == NULL || rules == NULL || room_id == 0u ||
        rules->min_players == 0u || rules->max_players < rules->min_players ||
        rules->max_players > DG_ROOM_PLAYER_MAX) {
        return TG_ERR_INVALID;
    }

    memset(room, 0, sizeof(*room));
    TgResult result = dg_canvas_init(&room->canvas, rules->canvas_width, rules->canvas_height);
    if (result != TG_OK) {
        return result;
    }

    room->room_id = room_id;
    room->phase = DG_ROOM_WAITING;
    room->rules = *rules;
    room->next_participant_id = 1u;
    dg_copy_string(room->room_name, sizeof(room->room_name), room_name);
    return TG_OK;
}

void dg_room_destroy(DgRoom *room)
{
    if (room == NULL) {
        return;
    }
    dg_canvas_destroy(&room->canvas);
    memset(room, 0, sizeof(*room));
}

TgResult dg_room_apply_event(
    DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
)
{
    if (room == NULL || event == NULL || effects == NULL) {
        return TG_ERR_INVALID;
    }
    memset(effects, 0, sizeof(*effects));

    switch (event->type) {
    case DG_ROOM_EVENT_PLAYER_JOIN:
        return dg_room_join(room, event, effects);
    case DG_ROOM_EVENT_PLAYER_READY:
        return dg_room_ready(room, event, effects);
    case DG_ROOM_EVENT_START_REQUEST:
        return dg_room_start(room, event, effects);
    case DG_ROOM_EVENT_DRAW_OPERATION:
        return dg_room_draw(room, event, effects);
    case DG_ROOM_EVENT_GUESS_SUBMITTED:
        return dg_room_guess(room, event, effects);
    case DG_ROOM_EVENT_PHASE_TIMEOUT:
        if (room->phase != DG_ROOM_DRAWING) {
            return dg_room_reject(room, event, effects, "no active round timer");
        }
        room->phase = DG_ROOM_ROUND_RESULT;
        return dg_room_broadcast(room, event, effects, "round timed out", false, NULL);
    case DG_ROOM_EVENT_PLAYER_LEAVE: {
        DgRoomParticipant *participant = dg_room_find_participant(room, event->participant_id);
        if (participant == NULL) {
            return dg_room_reject(room, event, effects, "participant not found");
        }
        participant->view.connected = false;
        TgResult result = dg_room_broadcast(room, event, effects, "player left", false, NULL);
        if (result == TG_OK) {
            DgRoomEffect *effect = &effects->items[effects->count - 1u];
            effect->has_connection_change = true;
            effect->participant_connected = false;
        }
        return result;
    }
    default:
        return TG_ERR_UNSUPPORTED;
    }
}

TgResult dg_room_build_snapshot(const DgRoom *room, DgRoomSnapshot *snapshot)
{
    if (room == NULL || snapshot == NULL || room->canvas.cells == NULL) {
        return TG_ERR_INVALID;
    }

    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->room_id = room->room_id;
    snapshot->phase = room->phase;
    snapshot->room_seq = room->next_event_seq;
    snapshot->owner_participant_id = room->owner_participant_id;
    snapshot->drawer_participant_id = room->drawer_participant_id;
    snapshot->participant_count = room->participant_count;
    dg_copy_string(snapshot->room_name, sizeof(snapshot->room_name), room->room_name);

    for (uint8_t i = 0u; i < room->participant_count; ++i) {
        snapshot->participants[i] = room->participants[i].view;
    }
    return dg_canvas_clone(&snapshot->canvas, &room->canvas);
}
