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
    effect->actor_participant_id = event->participant_id;
    effect->request_id = event->client_request_id;
    effect->room_seq = room->next_event_seq;
    effect->phase = room->phase;
    effect->round = room->has_session ? room->session.round : 0u;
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
    effect->actor_participant_id = event->participant_id;
    effect->request_id = event->client_request_id;
    effect->room_seq = ++room->next_event_seq;
    effect->phase = room->phase;
    effect->round = room->has_session ? room->session.round : 0u;
    effect->canvas_revision = room->canvas.revision;
    effect->clear_canvas = clear_canvas;
    effect->has_draw = draw != NULL;
    if (draw != NULL) {
        effect->draw = *draw;
    }
    dg_copy_string(effect->description, sizeof(effect->description), description);
    return TG_OK;
}

static void dg_room_remove_participant(DgRoom *room, uint64_t participant_id)
{
    uint8_t index = 0u;
    bool found = false;
    for (uint8_t i = 0u; i < room->participant_count; ++i) {
        if (room->participants[i].view.participant_id == participant_id) {
            index = i;
            found = true;
            break;
        }
    }
    if (!found) {
        return;
    }

    bool was_owner = (participant_id == room->owner_participant_id);
    for (uint8_t i = index; i + 1u < room->participant_count; ++i) {
        room->participants[i] = room->participants[i + 1u];
    }
    --room->participant_count;

    if (room->participant_count == 0u) {
        room->owner_participant_id = 0u;
    } else if (was_owner) {
        /* Domain model calls this appointRandomHost(); the first remaining
         * participant is picked deterministically rather than at random. */
        room->owner_participant_id = room->participants[0].view.participant_id;
    }
}

static void dg_room_record_blank_submission(DgRoom *room, uint64_t participant_id)
{
    if (dg_game_session_has_submitted_this_round(&room->session, participant_id)) {
        return;
    }

    DgSubmission blank;
    memset(&blank, 0, sizeof(blank));
    blank.owner_participant_id = participant_id;
    blank.is_blank = true;
    blank.type = dg_game_session_submission_type_this_round(&room->session);
    if (blank.type == DG_SUBMISSION_DRAWING) {
        if (dg_canvas_init(&blank.drawing, room->session.canvas_width, room->session.canvas_height) != TG_OK) {
            return;
        }
    }

    (void)dg_game_session_record_submission(&room->session, participant_id, &blank);
    if (blank.type == DG_SUBMISSION_DRAWING) {
        dg_canvas_destroy(&blank.drawing);
    }
}

static void dg_room_advance_if_round_complete(DgRoom *room)
{
    if (!dg_game_session_round_complete(&room->session)) {
        return;
    }
    (void)dg_game_session_advance_round(&room->session);
    if (room->session.finished) {
        room->phase = DG_ROOM_GALLERY;
    } else {
        room->phase = (dg_game_session_submission_type_this_round(&room->session) == DG_SUBMISSION_PROMPT)
            ? DG_ROOM_PROMPT_ROUND
            : DG_ROOM_DRAWING_ROUND;
    }
}

static void dg_room_disconnection_handling(DgRoom *room, uint64_t participant_id)
{
    if (room->config.mode != DG_ROOM_MODE_RELAY || !room->has_session) {
        return;
    }
    if (room->phase != DG_ROOM_PROMPT_ROUND && room->phase != DG_ROOM_DRAWING_ROUND) {
        return;
    }
    dg_room_record_blank_submission(room, participant_id);
    dg_room_advance_if_round_complete(room);
}

static bool dg_room_config_valid(const DgRoomConfig *config)
{
    if (config->min_players == 0u || config->max_players < config->min_players ||
        config->max_players > DG_ROOM_PLAYER_MAX) {
        return false;
    }
    if (config->mode == DG_ROOM_MODE_RELAY &&
        (config->rule.max_drawing_submit_seconds == 0u || config->rule.max_drawing_submit_seconds > 600u ||
         config->rule.max_prompt_submit_seconds == 0u || config->rule.max_prompt_submit_seconds > 600u)) {
        return false;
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
    if (room->participant_count >= room->config.max_players) {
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
    TgResult result = dg_room_broadcast(room, &assigned, effects, "player joined", false, NULL);
    if (result == TG_OK) {
        DgRoomEffect *effect = &effects->items[effects->count - 1u];
        effect->has_connection_change = true;
        effect->participant_connected = true;
        dg_copy_string(
            effect->participant_display_name,
            sizeof(effect->participant_display_name),
            participant->view.display_name
        );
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
    if (room->participant_count < room->config.min_players) {
        return dg_room_reject(room, event, effects, "not enough players");
    }

    if (room->config.mode == DG_ROOM_MODE_RELAY) {
        uint64_t participant_ids[DG_ROOM_PLAYER_MAX];
        for (uint8_t i = 0u; i < room->participant_count; ++i) {
            participant_ids[i] = room->participants[i].view.participant_id;
        }
        TgResult result = dg_game_session_init(
            &room->session,
            &room->config.rule,
            participant_ids,
            room->participant_count,
            DG_ROOM_RELAY_CANVAS_WIDTH,
            DG_ROOM_RELAY_CANVAS_HEIGHT
        );
        if (result != TG_OK) {
            return dg_room_reject(room, event, effects, "failed to start game session");
        }
        room->has_session = true;
        room->phase = DG_ROOM_PROMPT_ROUND;
        return dg_room_broadcast(room, event, effects, "relay game started", false, NULL);
    }

    room->drawer_participant_id = room->owner_participant_id;
    for (uint8_t i = 0u; i < room->participant_count; ++i) {
        room->participants[i].guessed_current_prompt = false;
    }
    dg_canvas_clear(&room->canvas);
    room->phase = DG_ROOM_GUESS_DRAWING;
    return dg_room_broadcast(room, event, effects, "round started", true, NULL);
}

static TgResult dg_room_submit_prompt(
    DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
)
{
    if (room->config.mode != DG_ROOM_MODE_RELAY || !room->has_session) {
        return dg_room_reject(room, event, effects, "no active relay game session");
    }
    if (dg_game_session_submission_type_this_round(&room->session) != DG_SUBMISSION_PROMPT) {
        return dg_room_reject(room, event, effects, "this round expects a drawing, not a prompt");
    }
    if (dg_room_find_participant(room, event->participant_id) == NULL) {
        return dg_room_reject(room, event, effects, "participant not found");
    }

    DgSubmission submission;
    memset(&submission, 0, sizeof(submission));
    submission.type = DG_SUBMISSION_PROMPT;
    submission.owner_participant_id = event->participant_id;
    dg_copy_string(submission.prompt_text, sizeof(submission.prompt_text), event->data.prompt_text);

    TgResult result = dg_game_session_record_submission(&room->session, event->participant_id, &submission);
    if (result != TG_OK) {
        return dg_room_reject(room, event, effects, "prompt submission rejected");
    }

    dg_room_advance_if_round_complete(room);
    return dg_room_broadcast(room, event, effects, "prompt submitted", false, NULL);
}

static TgResult dg_room_submit_drawing(
    DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
)
{
    if (room->config.mode != DG_ROOM_MODE_RELAY || !room->has_session) {
        return dg_room_reject(room, event, effects, "no active relay game session");
    }
    if (dg_game_session_submission_type_this_round(&room->session) != DG_SUBMISSION_DRAWING) {
        return dg_room_reject(room, event, effects, "this round expects a prompt, not a drawing");
    }
    if (dg_room_find_participant(room, event->participant_id) == NULL) {
        return dg_room_reject(room, event, effects, "participant not found");
    }

    DgDrawOperation operation = event->data.draw;
    if (room->session.rule.is_monochrome) {
        for (uint16_t i = 0u; i < operation.patch_count; ++i) {
            operation.patches[i].cell.color = 0u;
        }
    }
    operation.expected_canvas_revision = 0u;

    DgSubmission submission;
    memset(&submission, 0, sizeof(submission));
    submission.type = DG_SUBMISSION_DRAWING;
    submission.owner_participant_id = event->participant_id;
    if (dg_canvas_init(&submission.drawing, room->session.canvas_width, room->session.canvas_height) != TG_OK) {
        return dg_room_reject(room, event, effects, "failed to allocate drawing");
    }

    DgDrawRejectReason reason = dg_canvas_apply_operation(&submission.drawing, &operation, NULL);
    if (reason != DG_DRAW_ACCEPTED) {
        dg_canvas_destroy(&submission.drawing);
        return dg_room_reject(room, event, effects, dg_draw_reject_reason_string(reason));
    }

    TgResult result = dg_game_session_record_submission(&room->session, event->participant_id, &submission);
    dg_canvas_destroy(&submission.drawing);
    if (result != TG_OK) {
        return dg_room_reject(room, event, effects, "drawing submission rejected");
    }

    dg_room_advance_if_round_complete(room);
    return dg_room_broadcast(room, event, effects, "drawing submitted", false, NULL);
}

static TgResult dg_room_draw(
    DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
)
{
    if (room->config.mode != DG_ROOM_MODE_GUESS) {
        return dg_room_reject(room, event, effects, "room is not in guess mode");
    }
    if (room->phase != DG_ROOM_GUESS_DRAWING) {
        return dg_room_reject(room, event, effects, "drawing is not active");
    }
    if (event->participant_id != room->drawer_participant_id) {
        return dg_room_reject(room, event, effects, "only the drawer may draw");
    }

    DgDrawRejectReason reason = dg_canvas_apply_operation(
        &room->canvas,
        &event->data.draw,
        room->config.allowed_glyphs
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
    if (room->config.mode != DG_ROOM_MODE_GUESS) {
        return dg_room_reject(room, event, effects, "room is not in guess mode");
    }
    DgRoomParticipant *participant = dg_room_find_participant(room, event->participant_id);
    if (participant == NULL) {
        return dg_room_reject(room, event, effects, "participant not found");
    }
    if (room->phase != DG_ROOM_GUESS_DRAWING) {
        return dg_room_reject(room, event, effects, "guessing is not active");
    }
    if (event->participant_id == room->drawer_participant_id) {
        return dg_room_reject(room, event, effects, "drawer cannot guess");
    }
    if (strcmp(event->data.guess, room->config.prompt) != 0) {
        return dg_room_reject(room, event, effects, "incorrect guess");
    }

    participant->guessed_current_prompt = true;
    participant->view.score += 100u;
    room->phase = DG_ROOM_GUESS_ROUND_RESULT;
    return dg_room_broadcast(room, event, effects, "prompt guessed", false, NULL);
}

static TgResult dg_room_configure(
    DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
)
{
    if (event->participant_id != room->owner_participant_id) {
        return dg_room_reject(room, event, effects, "only the owner can configure the room");
    }
    if (room->phase != DG_ROOM_WAITING) {
        return dg_room_reject(room, event, effects, "room must be waiting to reconfigure");
    }
    const DgRoomConfig *new_config = &event->data.new_config;
    if (new_config->mode != room->config.mode) {
        return dg_room_reject(room, event, effects, "cannot change room mode after creation");
    }
    if (!dg_room_config_valid(new_config)) {
        return dg_room_reject(room, event, effects, "invalid configuration");
    }
    if (new_config->max_players < room->participant_count) {
        return dg_room_reject(room, event, effects, "cannot reduce capacity below current players");
    }

    room->config = *new_config;
    return dg_room_broadcast(room, event, effects, "room configured", false, NULL);
}

static TgResult dg_room_kick(
    DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
)
{
    if (event->participant_id != room->owner_participant_id) {
        return dg_room_reject(room, event, effects, "only the owner can kick");
    }
    uint64_t target_id = event->data.kick_target_id;
    if (target_id == room->owner_participant_id) {
        return dg_room_reject(room, event, effects, "the owner cannot kick themselves");
    }
    if (dg_room_find_participant(room, target_id) == NULL) {
        return dg_room_reject(room, event, effects, "target is no longer in the room");
    }

    dg_room_disconnection_handling(room, target_id);
    dg_room_remove_participant(room, target_id);

    DgRoomEvent broadcast_event = *event;
    broadcast_event.participant_id = target_id;
    TgResult result = dg_room_broadcast(room, &broadcast_event, effects, "player kicked", false, NULL);
    if (result == TG_OK) {
        DgRoomEffect *effect = &effects->items[effects->count - 1u];
        effect->has_connection_change = true;
        effect->participant_connected = false;
        effect->removed_player = true;
        /* participant_id had to become the removed target so the server can
         * route the target's own notice; restore the real actor here so the
         * kicker's own connection still gets its request_id echoed back. */
        effect->actor_participant_id = event->participant_id;
    }
    return result;
}

static TgResult dg_room_end_game(
    DgRoom *room,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
)
{
    if (event->participant_id != room->owner_participant_id) {
        return dg_room_reject(room, event, effects, "only the owner can end the game");
    }
    if (room->phase == DG_ROOM_WAITING) {
        return dg_room_reject(room, event, effects, "room is already waiting");
    }

    if (room->has_session) {
        dg_game_session_destroy(&room->session);
        room->has_session = false;
    }
    if (room->config.mode == DG_ROOM_MODE_GUESS) {
        room->drawer_participant_id = 0u;
        for (uint8_t i = 0u; i < room->participant_count; ++i) {
            room->participants[i].guessed_current_prompt = false;
        }
    }
    room->phase = DG_ROOM_WAITING;
    return dg_room_broadcast(room, event, effects, "game ended", false, NULL);
}

TgResult dg_room_init(
    DgRoom *room,
    uint64_t room_id,
    const DgRoomConfig *config
)
{
    if (room == NULL || config == NULL || room_id == 0u || !dg_room_config_valid(config)) {
        return TG_ERR_INVALID;
    }

    memset(room, 0, sizeof(*room));
    room->room_id = room_id;
    room->config = *config;
    room->phase = DG_ROOM_WAITING;
    room->next_participant_id = 1u;

    if (config->mode == DG_ROOM_MODE_GUESS) {
        TgResult result = dg_canvas_init(&room->canvas, config->canvas_width, config->canvas_height);
        if (result != TG_OK) {
            return result;
        }
    }
    return TG_OK;
}

void dg_room_destroy(DgRoom *room)
{
    if (room == NULL) {
        return;
    }
    dg_canvas_destroy(&room->canvas);
    dg_game_session_destroy(&room->session);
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
    case DG_ROOM_EVENT_START_REQUEST:
        return dg_room_start(room, event, effects);
    case DG_ROOM_EVENT_SUBMIT_PROMPT:
        return dg_room_submit_prompt(room, event, effects);
    case DG_ROOM_EVENT_SUBMIT_DRAWING:
        return dg_room_submit_drawing(room, event, effects);
    case DG_ROOM_EVENT_DRAW_OPERATION:
        return dg_room_draw(room, event, effects);
    case DG_ROOM_EVENT_GUESS_SUBMITTED:
        return dg_room_guess(room, event, effects);
    case DG_ROOM_EVENT_ROUND_TIMEOUT:
        if (room->config.mode == DG_ROOM_MODE_GUESS) {
            if (room->phase != DG_ROOM_GUESS_DRAWING) {
                return dg_room_reject(room, event, effects, "no active round timer");
            }
            room->phase = DG_ROOM_GUESS_ROUND_RESULT;
            return dg_room_broadcast(room, event, effects, "round timed out", false, NULL);
        }
        if (!room->has_session ||
            (room->phase != DG_ROOM_PROMPT_ROUND && room->phase != DG_ROOM_DRAWING_ROUND)) {
            return dg_room_reject(room, event, effects, "no active round timer");
        }
        for (size_t i = 0u; i < room->session.participant_count; ++i) {
            dg_room_record_blank_submission(room, room->session.participant_ids[i]);
        }
        dg_room_advance_if_round_complete(room);
        return dg_room_broadcast(room, event, effects, "round timed out", false, NULL);
    case DG_ROOM_EVENT_LEAVE: {
        DgRoomParticipant *participant = dg_room_find_participant(room, event->participant_id);
        if (participant == NULL) {
            return dg_room_reject(room, event, effects, "participant not found");
        }
        dg_room_disconnection_handling(room, event->participant_id);
        dg_room_remove_participant(room, event->participant_id);

        TgResult result = dg_room_broadcast(room, event, effects, "player left", false, NULL);
        if (result == TG_OK) {
            DgRoomEffect *effect = &effects->items[effects->count - 1u];
            effect->has_connection_change = true;
            effect->participant_connected = false;
            effect->removed_player = true;
        }
        return result;
    }
    case DG_ROOM_EVENT_CONFIGURE:
        return dg_room_configure(room, event, effects);
    case DG_ROOM_EVENT_KICK_PLAYER:
        return dg_room_kick(room, event, effects);
    case DG_ROOM_EVENT_END_GAME:
        return dg_room_end_game(room, event, effects);
    default:
        return TG_ERR_UNSUPPORTED;
    }
}

static DgWireSubmissionType dg_room_wire_submission_type(DgSubmissionType type)
{
    return (type == DG_SUBMISSION_DRAWING) ? DG_WIRE_SUBMISSION_DRAWING : DG_WIRE_SUBMISSION_PROMPT;
}

TgResult dg_room_build_snapshot(const DgRoom *room, DgRoomSnapshot *snapshot)
{
    if (room == NULL || snapshot == NULL) {
        return TG_ERR_INVALID;
    }

    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->room_id = room->room_id;
    dg_copy_string(snapshot->room_name, sizeof(snapshot->room_name), room->config.room_name);
    memcpy(snapshot->code, room->code, sizeof(snapshot->code));
    snapshot->mode = room->config.mode;
    snapshot->phase = room->phase;
    snapshot->room_seq = room->next_event_seq;
    snapshot->owner_participant_id = room->owner_participant_id;
    snapshot->drawer_participant_id = room->drawer_participant_id;
    snapshot->participant_count = room->participant_count;
    if (room->has_session) {
        snapshot->round = room->session.round;
        snapshot->total_rounds = room->session.total_rounds;
    }

    for (uint8_t i = 0u; i < room->participant_count; ++i) {
        snapshot->participants[i] = room->participants[i].view;
    }

    if (room->config.mode == DG_ROOM_MODE_GUESS) {
        if (room->canvas.cells == NULL) {
            return TG_ERR_INVALID;
        }
        TgResult result = dg_canvas_clone(&snapshot->canvas, &room->canvas);
        if (result != TG_OK) {
            return result;
        }
    }

    if (room->phase == DG_ROOM_GALLERY && room->has_session) {
        const DgThread *threads = NULL;
        size_t thread_count = 0u;
        if (dg_game_session_gallery(&room->session, &threads, &thread_count) == TG_OK) {
            snapshot->thread_count = (uint8_t)thread_count;
            for (size_t t = 0u; t < thread_count; ++t) {
                DgThreadView *view = &snapshot->threads[t];
                view->submission_count = (uint8_t)threads[t].submission_count;
                for (size_t s = 0u; s < threads[t].submission_count; ++s) {
                    const DgSubmission *submission = &threads[t].submissions[s];
                    DgSubmissionView *submission_view = &view->submissions[s];
                    submission_view->type = dg_room_wire_submission_type(submission->type);
                    submission_view->owner_participant_id = submission->owner_participant_id;
                    submission_view->is_blank = submission->is_blank;
                    if (submission->type == DG_SUBMISSION_PROMPT) {
                        dg_copy_string(
                            submission_view->prompt_text,
                            sizeof(submission_view->prompt_text),
                            submission->prompt_text
                        );
                    } else if (submission->drawing.cells != NULL) {
                        (void)dg_canvas_clone(&submission_view->drawing, &submission->drawing);
                    }
                }
            }
        }
    }

    return TG_OK;
}
