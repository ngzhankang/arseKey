#define _POSIX_C_SOURCE 200809L

#include "server/server_app.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

static bool dg_server_printable_text(const char *text)
{
    if (text == NULL || text[0] == '\0') {
        return false;
    }
    for (size_t i = 0u; text[i] != '\0'; ++i) {
        unsigned char character = (unsigned char)text[i];
        if (character < 0x20u || character > 0x7eu) {
            return false;
        }
    }
    return true;
}

static TgResult dg_server_set_nonblocking(int socket_fd)
{
    int flags = fcntl(socket_fd, F_GETFL, 0);
    if (flags < 0 || fcntl(socket_fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        return TG_ERR;
    }
    return TG_OK;
}

static uint64_t dg_server_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000);
}

static TgResult dg_server_queue_message(
    DgServerConnection *connection,
    DgMessageType message_type,
    uint64_t request_id,
    const uint8_t *payload,
    size_t payload_length
)
{
    if (connection == NULL || !connection->active ||
        connection->output_length >= DG_SERVER_OUTPUT_CAPACITY) {
        return TG_ERR_INVALID;
    }
    size_t frame_length = 0u;
    TgResult result = dg_protocol_encode_frame(
        connection->output + connection->output_length,
        DG_SERVER_OUTPUT_CAPACITY - connection->output_length,
        &frame_length,
        message_type,
        request_id,
        payload,
        payload_length
    );
    if (result == TG_OK) {
        connection->output_length += frame_length;
    }
    return result;
}

static TgResult dg_server_send_error(
    DgServerConnection *connection,
    uint64_t request_id,
    DgProtocolErrorCode code,
    uint64_t authoritative_revision,
    const char *message
)
{
    DgErrorResponse error;
    memset(&error, 0, sizeof(error));
    error.code = code;
    error.authoritative_revision = authoritative_revision;
    snprintf(error.message, sizeof(error.message), "%s", message != NULL ? message : "request rejected");

    uint8_t payload[256];
    size_t payload_length = 0u;
    TgResult result = dg_protocol_encode_error(payload, sizeof(payload), &payload_length, &error);
    if (result != TG_OK) {
        return result;
    }
    return dg_server_queue_message(connection, DG_MSG_S_ERROR, request_id, payload, payload_length);
}

static void dg_server_effect_to_delta(
    const DgRoom *room,
    const DgRoomEffect *effect,
    DgRoomDelta *delta
)
{
    memset(delta, 0, sizeof(*delta));
    delta->room_id = room->room_id;
    delta->room_seq = effect->room_seq;
    delta->phase = effect->phase;
    delta->round = effect->round;
    delta->owner_participant_id = room->owner_participant_id;
    delta->drawer_participant_id = room->drawer_participant_id;
    delta->canvas_revision = effect->canvas_revision;
    delta->participant_id = effect->participant_id;
    delta->has_connection_change = effect->has_connection_change;
    delta->participant_connected = effect->participant_connected;
    delta->participant_removed = effect->removed_player;
    if (effect->has_connection_change && effect->participant_connected && !effect->removed_player) {
        snprintf(
            delta->participant_display_name,
            sizeof(delta->participant_display_name),
            "%s",
            effect->participant_display_name
        );
    }
    delta->clear_canvas = effect->clear_canvas;
    delta->has_draw = effect->has_draw;
    delta->draw = effect->draw;
    snprintf(delta->description, sizeof(delta->description), "%s", effect->description);
}

static TgResult dg_server_broadcast_effect(
    DgServerApp *app,
    const DgRoom *room,
    const DgRoomEffect *effect
)
{
    DgRoomDelta delta;
    dg_server_effect_to_delta(room, effect, &delta);
    uint8_t payload[DG_PROTOCOL_PAYLOAD_MAX];
    size_t payload_length = 0u;
    TgResult result = dg_protocol_encode_room_delta(payload, sizeof(payload), &payload_length, &delta);
    if (result != TG_OK) {
        return result;
    }

    for (size_t i = 0u; i < DG_SERVER_CONNECTION_MAX; ++i) {
        DgServerConnection *target = &app->connections[i];
        if (!target->active || target->room_id != room->room_id) {
            continue;
        }
        if (effect->removed_player && target->participant_id == effect->participant_id) {
            /* Fires for both a voluntary leave and a kick (room.c cannot tell
             * the server which one from here), so the message stays neutral
             * rather than implying the departure was someone else's doing. */
            uint64_t removed_request_id = target->participant_id == effect->actor_participant_id
                ? effect->request_id
                : 0u;
            (void)dg_server_send_error(
                target,
                removed_request_id,
                DG_PROTOCOL_ERROR_NOT_FOUND,
                0u,
                "no longer a member of this room"
            );
            target->room_id = 0u;
            target->participant_id = 0u;
            continue;
        }
        uint64_t request_id = target->participant_id == effect->actor_participant_id
            ? effect->request_id
            : 0u;
        result = dg_server_queue_message(
            target,
            DG_MSG_S_ROOM_EVENT,
            request_id,
            payload,
            payload_length
        );
        if (result != TG_OK) {
            target->close_requested = true;
        }
    }
    return TG_OK;
}

static TgResult dg_server_process_effects(
    DgServerApp *app,
    DgServerConnection *requester,
    const DgRoomEffectList *effects
)
{
    const DgRoom *room = dg_room_manager_find_const(&app->rooms, requester->room_id);
    if (room == NULL) {
        return TG_ERR_NOT_FOUND;
    }
    for (size_t i = 0u; i < effects->count; ++i) {
        const DgRoomEffect *effect = &effects->items[i];
        TgResult result = TG_OK;
        if (effect->type == DG_ROOM_EFFECT_REJECT) {
            result = dg_server_send_error(
                requester,
                effect->request_id,
                DG_PROTOCOL_ERROR_CONFLICT,
                effect->canvas_revision,
                effect->description
            );
        } else if (effect->type == DG_ROOM_EFFECT_BROADCAST) {
            result = dg_server_broadcast_effect(app, room, effect);
        }
        if (result != TG_OK) {
            return result;
        }
    }
    return TG_OK;
}

static TgResult dg_server_submit_room_event(
    DgServerApp *app,
    DgServerConnection *connection,
    DgRoomEvent *event
)
{
    if (connection->room_id == 0u || connection->participant_id == 0u) {
        return dg_server_send_error(
            connection,
            event->client_request_id,
            DG_PROTOCOL_ERROR_BAD_PHASE,
            0u,
            "connection is not bound to a room"
        );
    }
    event->participant_id = connection->participant_id;
    DgRoomEffectList effects;
    TgResult result = dg_room_manager_submit(
        &app->rooms,
        connection->room_id,
        event,
        dg_server_now_ms(),
        &effects
    );
    if (result == TG_ERR_NOT_FOUND) {
        return dg_server_send_error(
            connection,
            event->client_request_id,
            DG_PROTOCOL_ERROR_NOT_FOUND,
            0u,
            "room not found"
        );
    }
    if (result != TG_OK) {
        return result;
    }
    return dg_server_process_effects(app, connection, &effects);
}

static TgResult dg_server_handle_hello(
    DgServerConnection *connection,
    const DgProtocolHeader *header,
    const uint8_t *payload
)
{
    if (connection->phase != DG_SERVER_CONNECTION_WAIT_HELLO) {
        return dg_server_send_error(
            connection,
            header->request_id,
            DG_PROTOCOL_ERROR_BAD_PHASE,
            0u,
            "hello already completed"
        );
    }
    DgHelloRequest request;
    if (dg_protocol_decode_hello_request(&request, payload, header->payload_length) != TG_OK ||
        !dg_server_printable_text(request.display_name)) {
        return dg_server_send_error(
            connection,
            header->request_id,
            DG_PROTOCOL_ERROR_BAD_MESSAGE,
            0u,
            "invalid hello payload"
        );
    }

    snprintf(connection->display_name, sizeof(connection->display_name), "%s", request.display_name);
    connection->phase = DG_SERVER_CONNECTION_READY;
    DgHelloResponse response = {connection->connection_id, connection->account_id};
    uint8_t encoded[32];
    size_t encoded_length = 0u;
    TgResult result = dg_protocol_encode_hello_response(
        encoded,
        sizeof(encoded),
        &encoded_length,
        &response
    );
    if (result != TG_OK) {
        return result;
    }
    return dg_server_queue_message(
        connection,
        DG_MSG_S_HELLO,
        header->request_id,
        encoded,
        encoded_length
    );
}

static TgResult dg_server_handle_create_room(
    DgServerApp *app,
    DgServerConnection *connection,
    const DgProtocolHeader *header,
    const uint8_t *payload
)
{
    if (connection->room_id != 0u) {
        return dg_server_send_error(
            connection,
            header->request_id,
            DG_PROTOCOL_ERROR_BAD_PHASE,
            0u,
            "leave the current room before creating another"
        );
    }
    DgCreateRoomRequest request;
    if (dg_protocol_decode_create_room(&request, payload, header->payload_length) != TG_OK) {
        return dg_server_send_error(
            connection,
            header->request_id,
            DG_PROTOCOL_ERROR_BAD_MESSAGE,
            0u,
            "invalid create-room payload"
        );
    }

    DgRoomBinding binding;
    DgRoomSnapshot snapshot;
    memset(&snapshot, 0, sizeof(snapshot));
    TgResult result = dg_room_manager_create(
        &app->rooms,
        &request,
        connection->account_id,
        connection->display_name,
        header->request_id,
        &binding,
        &snapshot
    );
    if (result != TG_OK) {
        DgProtocolErrorCode code = result == TG_ERR_NOMEM
            ? DG_PROTOCOL_ERROR_CAPACITY
            : DG_PROTOCOL_ERROR_BAD_MESSAGE;
        return dg_server_send_error(
            connection,
            header->request_id,
            code,
            0u,
            result == TG_ERR_NOMEM ? "server room capacity reached" : "room rules rejected"
        );
    }

    connection->room_id = binding.room_id;
    connection->participant_id = binding.participant_id;
    uint8_t encoded[DG_PROTOCOL_PAYLOAD_MAX];
    size_t encoded_length = 0u;
    result = dg_protocol_encode_room_snapshot(
        encoded,
        sizeof(encoded),
        &encoded_length,
        &snapshot
    );
    dg_room_snapshot_destroy(&snapshot);
    if (result != TG_OK) {
        return result;
    }
    return dg_server_queue_message(
        connection,
        DG_MSG_S_ROOM_SNAPSHOT,
        header->request_id,
        encoded,
        encoded_length
    );
}

static TgResult dg_server_handle_list_rooms(
    DgServerApp *app,
    DgServerConnection *connection,
    const DgProtocolHeader *header,
    const uint8_t *payload
)
{
    (void)payload;
    DgRoomListEntry entries[DG_SERVER_ROOM_MAX];
    size_t count = dg_room_manager_list_public(&app->rooms, entries, DG_SERVER_ROOM_MAX);

    uint8_t encoded[DG_PROTOCOL_PAYLOAD_MAX];
    size_t encoded_length = 0u;
    TgResult result = dg_protocol_encode_room_list(encoded, sizeof(encoded), &encoded_length, entries, count);
    if (result != TG_OK) {
        return result;
    }
    return dg_server_queue_message(connection, DG_MSG_S_ROOM_LIST, header->request_id, encoded, encoded_length);
}

static TgResult dg_server_handle_join_room(
    DgServerApp *app,
    DgServerConnection *connection,
    const DgProtocolHeader *header,
    const uint8_t *payload
)
{
    if (connection->room_id != 0u) {
        return dg_server_send_error(
            connection,
            header->request_id,
            DG_PROTOCOL_ERROR_BAD_PHASE,
            0u,
            "leave the current room before joining another"
        );
    }
    DgJoinRoomRequest request;
    if (dg_protocol_decode_join_room(&request, payload, header->payload_length) != TG_OK) {
        return dg_server_send_error(
            connection,
            header->request_id,
            DG_PROTOCOL_ERROR_BAD_MESSAGE,
            0u,
            "invalid join-room payload"
        );
    }

    DgRoom *room = dg_room_manager_find_by_code(&app->rooms, request.code);
    if (room == NULL) {
        return dg_server_send_error(
            connection,
            header->request_id,
            DG_PROTOCOL_ERROR_NOT_FOUND,
            0u,
            "room not found"
        );
    }
    uint64_t room_id = room->room_id;

    DgRoomEvent join;
    memset(&join, 0, sizeof(join));
    join.type = DG_ROOM_EVENT_PLAYER_JOIN;
    join.client_request_id = header->request_id;
    join.data.join.account_id = connection->account_id;
    snprintf(join.data.join.display_name, sizeof(join.data.join.display_name), "%s", connection->display_name);

    DgRoomEffectList effects;
    TgResult result = dg_room_manager_submit(&app->rooms, room_id, &join, dg_server_now_ms(), &effects);
    if (result != TG_OK || effects.count == 0u) {
        return dg_server_send_error(
            connection,
            header->request_id,
            DG_PROTOCOL_ERROR_INTERNAL,
            0u,
            "join failed"
        );
    }
    if (effects.items[0].type == DG_ROOM_EFFECT_REJECT) {
        return dg_server_send_error(
            connection,
            header->request_id,
            DG_PROTOCOL_ERROR_CONFLICT,
            0u,
            effects.items[0].description
        );
    }

    connection->room_id = room_id;
    connection->participant_id = effects.items[0].participant_id;

    DgRoomSnapshot snapshot;
    memset(&snapshot, 0, sizeof(snapshot));
    TgResult snapshot_result = dg_room_build_snapshot(room, &snapshot);
    if (snapshot_result != TG_OK) {
        return snapshot_result;
    }
    snapshot.self_participant_id = connection->participant_id;

    uint8_t encoded[DG_PROTOCOL_PAYLOAD_MAX];
    size_t encoded_length = 0u;
    snapshot_result = dg_protocol_encode_room_snapshot(encoded, sizeof(encoded), &encoded_length, &snapshot);
    dg_room_snapshot_destroy(&snapshot);
    if (snapshot_result != TG_OK) {
        return snapshot_result;
    }
    TgResult send_result = dg_server_queue_message(
        connection,
        DG_MSG_S_ROOM_SNAPSHOT,
        header->request_id,
        encoded,
        encoded_length
    );

    /* the joiner already has the fresh snapshot above; fan the roster change
     * out to whoever else is already in the room */
    for (size_t i = 0u; i < effects.count; ++i) {
        if (effects.items[i].type == DG_ROOM_EFFECT_BROADCAST) {
            (void)dg_server_broadcast_effect(app, room, &effects.items[i]);
        }
    }
    return send_result;
}

static bool dg_server_room_id_matches(DgServerConnection *connection, uint64_t room_id)
{
    return room_id != 0u && connection->room_id == room_id;
}

static TgResult dg_server_handle_start(
    DgServerApp *app,
    DgServerConnection *connection,
    const DgProtocolHeader *header,
    const uint8_t *payload
)
{
    DgRoomCommandRequest request;
    if (dg_protocol_decode_room_command(&request, payload, header->payload_length) != TG_OK ||
        !dg_server_room_id_matches(connection, request.room_id)) {
        return dg_server_send_error(connection, header->request_id, DG_PROTOCOL_ERROR_FORBIDDEN,
                                    0u, "start request does not match connection room");
    }
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_START_REQUEST;
    event.client_request_id = header->request_id;
    return dg_server_submit_room_event(app, connection, &event);
}

static TgResult dg_server_handle_draw(
    DgServerApp *app,
    DgServerConnection *connection,
    const DgProtocolHeader *header,
    const uint8_t *payload
)
{
    DgDrawRequest request;
    if (dg_protocol_decode_draw(&request, payload, header->payload_length) != TG_OK ||
        !dg_server_room_id_matches(connection, request.room_id)) {
        return dg_server_send_error(connection, header->request_id, DG_PROTOCOL_ERROR_FORBIDDEN,
                                    0u, "draw request does not match connection room");
    }
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_DRAW_OPERATION;
    event.client_request_id = header->request_id;
    event.data.draw = request.operation;
    return dg_server_submit_room_event(app, connection, &event);
}

static TgResult dg_server_handle_guess(
    DgServerApp *app,
    DgServerConnection *connection,
    const DgProtocolHeader *header,
    const uint8_t *payload
)
{
    DgGuessRequest request;
    if (dg_protocol_decode_guess(&request, payload, header->payload_length) != TG_OK ||
        !dg_server_room_id_matches(connection, request.room_id)) {
        return dg_server_send_error(connection, header->request_id, DG_PROTOCOL_ERROR_FORBIDDEN,
                                    0u, "guess request does not match connection room");
    }
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_GUESS_SUBMITTED;
    event.client_request_id = header->request_id;
    snprintf(event.data.guess, sizeof(event.data.guess), "%s", request.guess);
    return dg_server_submit_room_event(app, connection, &event);
}

static TgResult dg_server_handle_submit_prompt(
    DgServerApp *app,
    DgServerConnection *connection,
    const DgProtocolHeader *header,
    const uint8_t *payload
)
{
    DgSubmitPromptRequest request;
    if (dg_protocol_decode_submit_prompt(&request, payload, header->payload_length) != TG_OK ||
        !dg_server_room_id_matches(connection, request.room_id)) {
        return dg_server_send_error(connection, header->request_id, DG_PROTOCOL_ERROR_FORBIDDEN,
                                    0u, "submit-prompt request does not match connection room");
    }
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_SUBMIT_PROMPT;
    event.client_request_id = header->request_id;
    snprintf(event.data.prompt_text, sizeof(event.data.prompt_text), "%s", request.text);
    return dg_server_submit_room_event(app, connection, &event);
}

static TgResult dg_server_handle_submit_drawing(
    DgServerApp *app,
    DgServerConnection *connection,
    const DgProtocolHeader *header,
    const uint8_t *payload
)
{
    DgSubmitDrawingRequest request;
    if (dg_protocol_decode_submit_drawing(&request, payload, header->payload_length) != TG_OK ||
        !dg_server_room_id_matches(connection, request.room_id)) {
        return dg_server_send_error(connection, header->request_id, DG_PROTOCOL_ERROR_FORBIDDEN,
                                    0u, "submit-drawing request does not match connection room");
    }
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_SUBMIT_DRAWING;
    event.client_request_id = header->request_id;
    event.data.draw = request.operation;
    return dg_server_submit_room_event(app, connection, &event);
}

static TgResult dg_server_handle_configure_room(
    DgServerApp *app,
    DgServerConnection *connection,
    const DgProtocolHeader *header,
    const uint8_t *payload
)
{
    DgConfigureRoomRequest request;
    if (dg_protocol_decode_configure_room(&request, payload, header->payload_length) != TG_OK ||
        !dg_server_room_id_matches(connection, request.room_id)) {
        return dg_server_send_error(connection, header->request_id, DG_PROTOCOL_ERROR_FORBIDDEN,
                                    0u, "configure request does not match connection room");
    }
    const DgRoom *room = dg_room_manager_find_const(&app->rooms, connection->room_id);
    if (room == NULL) {
        return dg_server_send_error(connection, header->request_id, DG_PROTOCOL_ERROR_NOT_FOUND,
                                    0u, "room not found");
    }

    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_CONFIGURE;
    event.client_request_id = header->request_id;
    event.data.new_config.min_players = request.min_players;
    event.data.new_config.max_players = request.max_players;
    event.data.new_config.is_public = request.is_public;
    snprintf(
        event.data.new_config.room_name,
        sizeof(event.data.new_config.room_name),
        "%s",
        request.room_name
    );
    event.data.new_config.mode = room->config.mode;
    event.data.new_config.rule.is_monochrome = request.is_monochrome;
    event.data.new_config.rule.max_drawing_submit_seconds = request.max_drawing_submit_seconds;
    event.data.new_config.rule.max_prompt_submit_seconds = request.max_prompt_submit_seconds;
    event.data.new_config.canvas_width = request.canvas_width;
    event.data.new_config.canvas_height = request.canvas_height;
    snprintf(
        event.data.new_config.allowed_glyphs,
        sizeof(event.data.new_config.allowed_glyphs),
        "%s",
        request.allowed_glyphs
    );
    snprintf(event.data.new_config.prompt, sizeof(event.data.new_config.prompt), "%s", request.prompt);
    return dg_server_submit_room_event(app, connection, &event);
}

static TgResult dg_server_handle_kick_player(
    DgServerApp *app,
    DgServerConnection *connection,
    const DgProtocolHeader *header,
    const uint8_t *payload
)
{
    DgKickPlayerRequest request;
    if (dg_protocol_decode_kick_player(&request, payload, header->payload_length) != TG_OK ||
        !dg_server_room_id_matches(connection, request.room_id)) {
        return dg_server_send_error(connection, header->request_id, DG_PROTOCOL_ERROR_FORBIDDEN,
                                    0u, "kick request does not match connection room");
    }
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_KICK_PLAYER;
    event.client_request_id = header->request_id;
    event.data.kick_target_id = request.target_participant_id;
    return dg_server_submit_room_event(app, connection, &event);
}

static TgResult dg_server_handle_leave_room(
    DgServerApp *app,
    DgServerConnection *connection,
    const DgProtocolHeader *header,
    const uint8_t *payload
)
{
    DgRoomCommandRequest request;
    if (dg_protocol_decode_room_command(&request, payload, header->payload_length) != TG_OK ||
        !dg_server_room_id_matches(connection, request.room_id)) {
        return dg_server_send_error(connection, header->request_id, DG_PROTOCOL_ERROR_FORBIDDEN,
                                    0u, "leave request does not match connection room");
    }
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_LEAVE;
    event.client_request_id = header->request_id;
    return dg_server_submit_room_event(app, connection, &event);
}

static TgResult dg_server_handle_end_game(
    DgServerApp *app,
    DgServerConnection *connection,
    const DgProtocolHeader *header,
    const uint8_t *payload
)
{
    DgRoomCommandRequest request;
    if (dg_protocol_decode_room_command(&request, payload, header->payload_length) != TG_OK ||
        !dg_server_room_id_matches(connection, request.room_id)) {
        return dg_server_send_error(connection, header->request_id, DG_PROTOCOL_ERROR_FORBIDDEN,
                                    0u, "end-game request does not match connection room");
    }
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_END_GAME;
    event.client_request_id = header->request_id;
    return dg_server_submit_room_event(app, connection, &event);
}

static TgResult dg_server_handle_frame(
    DgServerApp *app,
    DgServerConnection *connection,
    const DgProtocolHeader *header,
    const uint8_t *payload
)
{
    if (header->message_type == DG_MSG_C_HELLO) {
        return dg_server_handle_hello(connection, header, payload);
    }
    if (connection->phase != DG_SERVER_CONNECTION_READY) {
        return dg_server_send_error(connection, header->request_id, DG_PROTOCOL_ERROR_BAD_PHASE,
                                    0u, "complete hello before sending requests");
    }

    switch ((DgMessageType)header->message_type) {
    case DG_MSG_C_LIST_ROOMS:
        return dg_server_handle_list_rooms(app, connection, header, payload);
    case DG_MSG_C_CREATE_ROOM:
        return dg_server_handle_create_room(app, connection, header, payload);
    case DG_MSG_C_JOIN_ROOM:
        return dg_server_handle_join_room(app, connection, header, payload);
    case DG_MSG_C_START_GAME:
        return dg_server_handle_start(app, connection, header, payload);
    case DG_MSG_C_DRAW_OPERATION:
        return dg_server_handle_draw(app, connection, header, payload);
    case DG_MSG_C_SUBMIT_GUESS:
        return dg_server_handle_guess(app, connection, header, payload);
    case DG_MSG_C_SUBMIT_PROMPT:
        return dg_server_handle_submit_prompt(app, connection, header, payload);
    case DG_MSG_C_SUBMIT_DRAWING:
        return dg_server_handle_submit_drawing(app, connection, header, payload);
    case DG_MSG_C_CONFIGURE_ROOM:
        return dg_server_handle_configure_room(app, connection, header, payload);
    case DG_MSG_C_KICK_PLAYER:
        return dg_server_handle_kick_player(app, connection, header, payload);
    case DG_MSG_C_LEAVE_ROOM:
        return dg_server_handle_leave_room(app, connection, header, payload);
    case DG_MSG_C_END_GAME:
        return dg_server_handle_end_game(app, connection, header, payload);
    default:
        return dg_server_send_error(connection, header->request_id, DG_PROTOCOL_ERROR_BAD_MESSAGE,
                                    0u, "message type is not valid in this server phase");
    }
}

static TgResult dg_server_process_input(DgServerApp *app, DgServerConnection *connection)
{
    while (connection->input_length > 0u) {
        DgProtocolHeader header;
        size_t frame_length = 0u;
        TgResult result = dg_protocol_peek_frame(
            connection->input,
            connection->input_length,
            &header,
            &frame_length
        );
        if (result == TG_ERR_NOT_FOUND) {
            return TG_OK;
        }
        if (result != TG_OK) {
            return result;
        }
        result = dg_server_handle_frame(
            app,
            connection,
            &header,
            connection->input + DG_PROTOCOL_HEADER_SIZE
        );
        if (result != TG_OK) {
            return result;
        }
        size_t remaining = connection->input_length - frame_length;
        memmove(connection->input, connection->input + frame_length, remaining);
        connection->input_length = remaining;
    }
    return TG_OK;
}

static TgResult dg_server_flush_output(DgServerConnection *connection)
{
    while (connection->output_length > 0u) {
        ssize_t sent = send(
            connection->socket_fd,
            connection->output,
            connection->output_length,
            MSG_NOSIGNAL
        );
        if (sent > 0) {
            size_t remaining = connection->output_length - (size_t)sent;
            memmove(connection->output, connection->output + sent, remaining);
            connection->output_length = remaining;
            continue;
        }
        if (sent < 0 && errno == EINTR) {
            continue;
        }
        if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return TG_OK;
        }
        return TG_ERR;
    }
    return TG_OK;
}

static TgResult dg_server_read_input(DgServerApp *app, DgServerConnection *connection)
{
    for (;;) {
        if (connection->input_length == DG_SERVER_INPUT_CAPACITY) {
            return TG_ERR_NOMEM;
        }
        ssize_t received = recv(
            connection->socket_fd,
            connection->input + connection->input_length,
            DG_SERVER_INPUT_CAPACITY - connection->input_length,
            0
        );
        if (received > 0) {
            connection->input_length += (size_t)received;
            TgResult result = dg_server_process_input(app, connection);
            if (result != TG_OK) {
                return result;
            }
            continue;
        }
        if (received == 0) {
            return TG_ERR;
        }
        if (errno == EINTR) {
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return TG_OK;
        }
        return TG_ERR;
    }
}

static void dg_server_close_connection(DgServerApp *app, size_t connection_index)
{
    DgServerConnection *connection = &app->connections[connection_index];
    if (!connection->active) {
        return;
    }
    uint64_t room_id = connection->room_id;
    uint64_t participant_id = connection->participant_id;
    close(connection->socket_fd);
    memset(connection, 0, sizeof(*connection));
    connection->socket_fd = -1;

    if (room_id != 0u && participant_id != 0u) {
        DgRoomEvent event;
        memset(&event, 0, sizeof(event));
        event.type = DG_ROOM_EVENT_LEAVE;
        event.participant_id = participant_id;
        DgRoomEffectList effects;
        if (dg_room_manager_submit(&app->rooms, room_id, &event, dg_server_now_ms(), &effects) == TG_OK) {
            const DgRoom *room = dg_room_manager_find_const(&app->rooms, room_id);
            if (room != NULL) {
                for (size_t i = 0u; i < effects.count; ++i) {
                    if (effects.items[i].type == DG_ROOM_EFFECT_BROADCAST) {
                        (void)dg_server_broadcast_effect(app, room, &effects.items[i]);
                    }
                }
            }
            (void)dg_room_manager_close_if_empty(&app->rooms, room_id);
        }
    }
}

static void dg_server_room_timeout_callback(void *context, const DgRoom *room, const DgRoomEffectList *effects)
{
    DgServerApp *app = context;
    for (size_t i = 0u; i < effects->count; ++i) {
        if (effects->items[i].type == DG_ROOM_EFFECT_BROADCAST) {
            (void)dg_server_broadcast_effect(app, room, &effects->items[i]);
        }
    }
}

static void dg_server_accept_connections(DgServerApp *app)
{
    for (;;) {
        int socket_fd = accept(app->listener_fd, NULL, NULL);
        if (socket_fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            return;
        }
        if (dg_server_set_nonblocking(socket_fd) != TG_OK) {
            close(socket_fd);
            continue;
        }

        DgServerConnection *slot = NULL;
        for (size_t i = 0u; i < DG_SERVER_CONNECTION_MAX; ++i) {
            if (!app->connections[i].active) {
                slot = &app->connections[i];
                break;
            }
        }
        if (slot == NULL) {
            close(socket_fd);
            continue;
        }
        memset(slot, 0, sizeof(*slot));
        slot->active = true;
        slot->socket_fd = socket_fd;
        slot->connection_id = app->next_connection_id++;
        slot->account_id = slot->connection_id;
        slot->phase = DG_SERVER_CONNECTION_WAIT_HELLO;
    }
}

TgResult dg_server_app_init(DgServerApp *app, const char *bind_address, uint16_t port)
{
    if (app == NULL || bind_address == NULL) {
        return TG_ERR_INVALID;
    }
    memset(app, 0, sizeof(*app));
    app->listener_fd = -1;
    for (size_t i = 0u; i < DG_SERVER_CONNECTION_MAX; ++i) {
        app->connections[i].socket_fd = -1;
    }
    dg_room_manager_init(&app->rooms);
    app->next_connection_id = 1u;

    int listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0) {
        dg_server_app_destroy(app);
        return TG_ERR;
    }
    app->listener_fd = listener;
    int reuse = 1;
    (void)setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    if (dg_server_set_nonblocking(listener) != TG_OK) {
        dg_server_app_destroy(app);
        return TG_ERR;
    }

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    if (inet_pton(AF_INET, bind_address, &address.sin_addr) != 1 ||
        bind(listener, (struct sockaddr *)&address, sizeof(address)) < 0 ||
        listen(listener, 32) < 0) {
        dg_server_app_destroy(app);
        return TG_ERR;
    }

    socklen_t address_length = sizeof(address);
    if (getsockname(listener, (struct sockaddr *)&address, &address_length) < 0) {
        dg_server_app_destroy(app);
        return TG_ERR;
    }
    app->bound_port = ntohs(address.sin_port);
    app->running = true;
    return TG_OK;
}

void dg_server_app_destroy(DgServerApp *app)
{
    if (app == NULL) {
        return;
    }
    for (size_t i = 0u; i < DG_SERVER_CONNECTION_MAX; ++i) {
        if (app->connections[i].active) {
            close(app->connections[i].socket_fd);
        }
    }
    if (app->listener_fd >= 0) {
        close(app->listener_fd);
    }
    dg_room_manager_destroy(&app->rooms);
    memset(app, 0, sizeof(*app));
    app->listener_fd = -1;
}

TgResult dg_server_app_tick(DgServerApp *app, int timeout_ms)
{
    if (app == NULL || !app->running || app->listener_fd < 0 || timeout_ms < 0) {
        return TG_ERR_INVALID;
    }

    struct pollfd poll_fds[DG_SERVER_CONNECTION_MAX + 1u];
    size_t connection_indices[DG_SERVER_CONNECTION_MAX];
    size_t poll_count = 1u;
    poll_fds[0] = (struct pollfd){app->listener_fd, POLLIN, 0};
    for (size_t i = 0u; i < DG_SERVER_CONNECTION_MAX; ++i) {
        DgServerConnection *connection = &app->connections[i];
        if (!connection->active) {
            continue;
        }
        short events = POLLIN;
        if (connection->output_length > 0u) {
            events |= POLLOUT;
        }
        poll_fds[poll_count] = (struct pollfd){connection->socket_fd, events, 0};
        connection_indices[poll_count - 1u] = i;
        ++poll_count;
    }

    int ready = poll(poll_fds, poll_count, timeout_ms);
    if (ready < 0) {
        return errno == EINTR ? TG_OK : TG_ERR;
    }
    if ((poll_fds[0].revents & POLLIN) != 0) {
        dg_server_accept_connections(app);
    }

    for (size_t poll_index = 1u; poll_index < poll_count; ++poll_index) {
        size_t connection_index = connection_indices[poll_index - 1u];
        DgServerConnection *connection = &app->connections[connection_index];
        if (!connection->active) {
            continue;
        }
        short revents = poll_fds[poll_index].revents;
        if ((revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
            dg_server_close_connection(app, connection_index);
            continue;
        }
        if ((revents & POLLIN) != 0 && dg_server_read_input(app, connection) != TG_OK) {
            dg_server_close_connection(app, connection_index);
            continue;
        }
        if (connection->active && connection->output_length > 0u &&
            dg_server_flush_output(connection) != TG_OK) {
            dg_server_close_connection(app, connection_index);
        }
    }
    for (size_t i = 0u; i < DG_SERVER_CONNECTION_MAX; ++i) {
        if (app->connections[i].active && app->connections[i].close_requested) {
            dg_server_close_connection(app, i);
        }
    }
    dg_room_manager_tick(&app->rooms, dg_server_now_ms(), dg_server_room_timeout_callback, app);
    return TG_OK;
}

TgResult dg_server_app_run(DgServerApp *app, const volatile sig_atomic_t *stop_requested)
{
    if (app == NULL) {
        return TG_ERR_INVALID;
    }
    while (app->running && (stop_requested == NULL || *stop_requested == 0)) {
        TgResult result = dg_server_app_tick(app, 50);
        if (result != TG_OK) {
            return result;
        }
    }
    return TG_OK;
}
