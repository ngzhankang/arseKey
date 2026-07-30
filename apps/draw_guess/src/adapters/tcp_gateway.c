#define _POSIX_C_SOURCE 200809L

#include "adapters/tcp_gateway.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <draw_protocol/protocol.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

static TgResult dg_tcp_push_event(DgEventQueue *events, DgClientEvent *event)
{
    if (!dg_event_queue_push(events, event)) {
        dg_event_destroy(event);
        return TG_ERR_NOMEM;
    }
    return TG_OK;
}

static TgResult dg_tcp_push_message(
    DgTcpGateway *gateway,
    DgEventQueue *events,
    DgEventType type,
    uint64_t request_id,
    const char *message
)
{
    DgClientEvent event;
    memset(&event, 0, sizeof(event));
    event.domain = DG_EVENT_ONLINE;
    event.type = type;
    event.request_id = request_id;
    event.generation = gateway->generation;
    snprintf(event.message, sizeof(event.message), "%s", message != NULL ? message : "");
    return dg_tcp_push_event(events, &event);
}

static void dg_tcp_close_socket(DgTcpGateway *gateway)
{
    if (gateway->socket_fd >= 0) {
        close(gateway->socket_fd);
    }
    gateway->socket_fd = -1;
    gateway->phase = DG_TCP_DISCONNECTED;
    gateway->room_id = 0u;
    gateway->input_length = 0u;
    gateway->output_length = 0u;
}

static TgResult dg_tcp_fail(DgTcpGateway *gateway, DgEventQueue *events, const char *message)
{
    uint64_t request_id = gateway->connect_request_id;
    dg_tcp_close_socket(gateway);
    return dg_tcp_push_message(
        gateway,
        events,
        DG_EVENT_ONLINE_DISCONNECTED,
        request_id,
        message
    );
}

static TgResult dg_tcp_set_nonblocking(int socket_fd)
{
    int flags = fcntl(socket_fd, F_GETFL, 0);
    return flags >= 0 && fcntl(socket_fd, F_SETFL, flags | O_NONBLOCK) >= 0
        ? TG_OK
        : TG_ERR;
}

static TgResult dg_tcp_queue_frame(
    DgTcpGateway *gateway,
    DgMessageType message_type,
    uint64_t request_id,
    const uint8_t *payload,
    size_t payload_length
)
{
    if (gateway->output_length >= DG_TCP_OUTPUT_CAPACITY) {
        return TG_ERR_NOMEM;
    }
    size_t frame_length = 0u;
    TgResult result = dg_protocol_encode_frame(
        gateway->output + gateway->output_length,
        DG_TCP_OUTPUT_CAPACITY - gateway->output_length,
        &frame_length,
        message_type,
        request_id,
        payload,
        payload_length
    );
    if (result == TG_OK) {
        gateway->output_length += frame_length;
    }
    return result;
}

static TgResult dg_tcp_queue_hello(DgTcpGateway *gateway)
{
    DgHelloRequest request;
    memset(&request, 0, sizeof(request));
    snprintf(request.display_name, sizeof(request.display_name), "local-player");
    uint8_t payload[64];
    size_t payload_length = 0u;
    TgResult result = dg_protocol_encode_hello_request(
        payload,
        sizeof(payload),
        &payload_length,
        &request
    );
    if (result != TG_OK) {
        return result;
    }
    gateway->phase = DG_TCP_WAIT_HELLO;
    return dg_tcp_queue_frame(
        gateway,
        DG_MSG_C_HELLO,
        gateway->connect_request_id,
        payload,
        payload_length
    );
}

static TgResult dg_tcp_flush(DgTcpGateway *gateway)
{
    while (gateway->output_length > 0u) {
        ssize_t sent = send(
            gateway->socket_fd,
            gateway->output,
            gateway->output_length,
            MSG_NOSIGNAL
        );
        if (sent > 0) {
            size_t remaining = gateway->output_length - (size_t)sent;
            memmove(gateway->output, gateway->output + sent, remaining);
            gateway->output_length = remaining;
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

static TgResult dg_tcp_handle_frame(
    DgTcpGateway *gateway,
    const DgProtocolHeader *header,
    const uint8_t *payload,
    DgEventQueue *events
)
{
    if (header->message_type == DG_MSG_S_HELLO) {
        DgHelloResponse response;
        if (gateway->phase != DG_TCP_WAIT_HELLO ||
            dg_protocol_decode_hello_response(&response, payload, header->payload_length) != TG_OK) {
            return TG_ERR_INVALID;
        }
        gateway->phase = DG_TCP_READY;
        TgResult result = dg_tcp_push_message(
            gateway,
            events,
            DG_EVENT_ONLINE_CONNECTED,
            header->request_id,
            "connected to TCP server"
        );
        if (result == TG_OK) {
            gateway->connect_request_id = 0u;
        }
        return result;
    }
    if (header->message_type == DG_MSG_S_ROOM_SNAPSHOT) {
        DgRoomSnapshot *snapshot = calloc(1u, sizeof(*snapshot));
        if (snapshot == NULL) {
            return TG_ERR_NOMEM;
        }
        TgResult result = dg_protocol_decode_room_snapshot(
            snapshot,
            payload,
            header->payload_length
        );
        if (result != TG_OK) {
            free(snapshot);
            return result;
        }
        gateway->room_id = snapshot->room_id;
        DgClientEvent event;
        memset(&event, 0, sizeof(event));
        event.domain = DG_EVENT_ONLINE;
        event.type = DG_EVENT_ROOM_SNAPSHOT;
        event.request_id = header->request_id;
        event.generation = gateway->generation;
        event.payload = snapshot;
        event.destroy_payload = dg_room_snapshot_payload_destroy;
        snprintf(event.message, sizeof(event.message), "room snapshot received from server");
        return dg_tcp_push_event(events, &event);
    }
    if (header->message_type == DG_MSG_S_ROOM_EVENT) {
        DgRoomDelta *delta = calloc(1u, sizeof(*delta));
        if (delta == NULL) {
            return TG_ERR_NOMEM;
        }
        TgResult result = dg_protocol_decode_room_delta(delta, payload, header->payload_length);
        if (result != TG_OK) {
            free(delta);
            return result;
        }
        DgClientEvent event;
        memset(&event, 0, sizeof(event));
        event.domain = DG_EVENT_ONLINE;
        event.type = DG_EVENT_ROOM_DELTA;
        event.request_id = header->request_id;
        event.generation = gateway->generation;
        event.payload = delta;
        event.destroy_payload = free;
        snprintf(event.message, sizeof(event.message), "%s", delta->description);
        return dg_tcp_push_event(events, &event);
    }
    if (header->message_type == DG_MSG_S_ROOM_LIST) {
        DgRoomListPayload *list = calloc(1u, sizeof(*list));
        if (list == NULL) {
            return TG_ERR_NOMEM;
        }
        TgResult result = dg_protocol_decode_room_list(
            list->entries,
            DG_CLIENT_ROOM_LIST_MAX,
            &list->entry_count,
            payload,
            header->payload_length
        );
        if (result != TG_OK) {
            free(list);
            return result;
        }
        DgClientEvent event;
        memset(&event, 0, sizeof(event));
        event.domain = DG_EVENT_ONLINE;
        event.type = DG_EVENT_ROOM_LIST;
        event.request_id = header->request_id;
        event.generation = gateway->generation;
        event.payload = list;
        event.destroy_payload = free;
        snprintf(event.message, sizeof(event.message), "room list received (%zu)", list->entry_count);
        return dg_tcp_push_event(events, &event);
    }
    if (header->message_type == DG_MSG_S_ERROR) {
        DgErrorResponse error;
        if (dg_protocol_decode_error(&error, payload, header->payload_length) != TG_OK) {
            return TG_ERR_INVALID;
        }
        DgClientEvent event;
        memset(&event, 0, sizeof(event));
        event.domain = DG_EVENT_ONLINE;
        event.type = DG_EVENT_REQUEST_REJECTED;
        event.request_id = header->request_id;
        event.generation = gateway->generation;
        event.authoritative_revision = error.authoritative_revision;
        event.error_code = error.code;
        snprintf(event.message, sizeof(event.message), "%s", error.message);
        return dg_tcp_push_event(events, &event);
    }
    return dg_tcp_push_message(
        gateway,
        events,
        DG_EVENT_REQUEST_REJECTED,
        header->request_id,
        "unexpected server message"
    );
}

static TgResult dg_tcp_process_input(DgTcpGateway *gateway, DgEventQueue *events)
{
    while (gateway->input_length > 0u) {
        DgProtocolHeader header;
        size_t frame_length = 0u;
        TgResult result = dg_protocol_peek_frame(
            gateway->input,
            gateway->input_length,
            &header,
            &frame_length
        );
        if (result == TG_ERR_NOT_FOUND) {
            return TG_OK;
        }
        if (result != TG_OK) {
            return result;
        }
        result = dg_tcp_handle_frame(
            gateway,
            &header,
            gateway->input + DG_PROTOCOL_HEADER_SIZE,
            events
        );
        if (result != TG_OK) {
            return result;
        }
        size_t remaining = gateway->input_length - frame_length;
        memmove(gateway->input, gateway->input + frame_length, remaining);
        gateway->input_length = remaining;
    }
    return TG_OK;
}

static TgResult dg_tcp_read(DgTcpGateway *gateway, DgEventQueue *events)
{
    for (;;) {
        if (gateway->input_length == DG_TCP_INPUT_CAPACITY) {
            return TG_ERR_NOMEM;
        }
        ssize_t received = recv(
            gateway->socket_fd,
            gateway->input + gateway->input_length,
            DG_TCP_INPUT_CAPACITY - gateway->input_length,
            0
        );
        if (received > 0) {
            gateway->input_length += (size_t)received;
            TgResult result = dg_tcp_process_input(gateway, events);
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

static TgResult dg_tcp_poll_impl(void *state, DgEventQueue *events)
{
    DgTcpGateway *gateway = state;
    if (gateway->phase == DG_TCP_DISCONNECTED) {
        return TG_OK;
    }
    short requested = POLLIN;
    if (gateway->phase == DG_TCP_CONNECTING || gateway->output_length > 0u) {
        requested |= POLLOUT;
    }
    struct pollfd poll_fd = {gateway->socket_fd, requested, 0};
    int ready = poll(&poll_fd, 1u, 0);
    if (ready < 0) {
        if (errno == EINTR) {
            return TG_OK;
        }
        return dg_tcp_fail(gateway, events, "TCP poll failed");
    }
    if (ready == 0) {
        return TG_OK;
    }
    if ((poll_fd.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
        return dg_tcp_fail(gateway, events, "TCP connection lost");
    }
    if (gateway->phase == DG_TCP_CONNECTING && (poll_fd.revents & POLLOUT) != 0) {
        int socket_error = 0;
        socklen_t error_length = sizeof(socket_error);
        if (getsockopt(gateway->socket_fd, SOL_SOCKET, SO_ERROR, &socket_error, &error_length) < 0 ||
            socket_error != 0 || dg_tcp_queue_hello(gateway) != TG_OK) {
            return dg_tcp_fail(gateway, events, "TCP connect failed");
        }
    }
    if (gateway->output_length > 0u && dg_tcp_flush(gateway) != TG_OK) {
        return dg_tcp_fail(gateway, events, "TCP send failed");
    }
    if ((poll_fd.revents & POLLIN) != 0 && dg_tcp_read(gateway, events) != TG_OK) {
        return dg_tcp_fail(gateway, events, "TCP receive or protocol decode failed");
    }
    return TG_OK;
}

static TgResult dg_tcp_connect_impl(void *state, uint64_t request_id, DgEventQueue *events)
{
    DgTcpGateway *gateway = state;
    if (gateway->phase != DG_TCP_DISCONNECTED) {
        return dg_tcp_push_message(
            gateway,
            events,
            DG_EVENT_REQUEST_REJECTED,
            request_id,
            "TCP gateway is already connecting or connected"
        );
    }

    int socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_fd < 0 || dg_tcp_set_nonblocking(socket_fd) != TG_OK) {
        if (socket_fd >= 0) close(socket_fd);
        ++gateway->generation;
        gateway->connect_request_id = request_id;
        return dg_tcp_push_message(gateway, events, DG_EVENT_ONLINE_DISCONNECTED,
                                   request_id, "could not create TCP socket");
    }

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(gateway->port);
    if (inet_pton(AF_INET, gateway->host, &address.sin_addr) != 1) {
        close(socket_fd);
        ++gateway->generation;
        gateway->connect_request_id = request_id;
        return dg_tcp_push_message(gateway, events, DG_EVENT_ONLINE_DISCONNECTED,
                                   request_id, "TCP host must be an IPv4 address");
    }

    gateway->socket_fd = socket_fd;
    gateway->connect_request_id = request_id;
    ++gateway->generation;
    int result = connect(socket_fd, (struct sockaddr *)&address, sizeof(address));
    if (result == 0) {
        if (dg_tcp_queue_hello(gateway) != TG_OK) {
            return dg_tcp_fail(gateway, events, "could not queue hello");
        }
        return TG_OK;
    }
    if (errno == EINPROGRESS) {
        gateway->phase = DG_TCP_CONNECTING;
        return TG_OK;
    }
    return dg_tcp_fail(gateway, events, "TCP connect failed");
}

static TgResult dg_tcp_require_ready(
    DgTcpGateway *gateway,
    uint64_t request_id,
    DgEventQueue *events
)
{
    if (gateway->phase == DG_TCP_READY) {
        return TG_OK;
    }
    return dg_tcp_push_message(gateway, events, DG_EVENT_REQUEST_REJECTED,
                               request_id, "TCP hello is not complete");
}

static TgResult dg_tcp_create_room_impl(void *state, uint64_t request_id, DgEventQueue *events)
{
    DgTcpGateway *gateway = state;
    TgResult result = dg_tcp_require_ready(gateway, request_id, events);
    if (result != TG_OK || gateway->phase != DG_TCP_READY) return result;
    DgCreateRoomRequest request;
    memset(&request, 0, sizeof(request));
    snprintf(request.room_name, sizeof(request.room_name), "Architecture Lab");
    request.min_players = 1u;
    request.max_players = 8u;
    request.is_public = true;
    request.mode = DG_ROOM_MODE_GUESS;
    request.canvas_width = 48u;
    request.canvas_height = 16u;
    snprintf(request.allowed_glyphs, sizeof(request.allowed_glyphs), " <>/\\|_-.oO#*@+");
    snprintf(request.prompt, sizeof(request.prompt), "cat");
    uint8_t payload[512];
    size_t payload_length = 0u;
    result = dg_protocol_encode_create_room(payload, sizeof(payload), &payload_length, &request);
    return result == TG_OK
        ? dg_tcp_queue_frame(gateway, DG_MSG_C_CREATE_ROOM, request_id, payload, payload_length)
        : result;
}

static TgResult dg_tcp_list_rooms_impl(void *state, uint64_t request_id, DgEventQueue *events)
{
    DgTcpGateway *gateway = state;
    TgResult result = dg_tcp_require_ready(gateway, request_id, events);
    if (result != TG_OK || gateway->phase != DG_TCP_READY) return result;
    return dg_tcp_queue_frame(gateway, DG_MSG_C_LIST_ROOMS, request_id, NULL, 0u);
}

static TgResult dg_tcp_join_room_impl(
    void *state, uint64_t request_id, const char *code, DgEventQueue *events
)
{
    DgTcpGateway *gateway = state;
    TgResult result = dg_tcp_require_ready(gateway, request_id, events);
    if (result != TG_OK || gateway->phase != DG_TCP_READY) return result;
    if (code == NULL) return TG_ERR_INVALID;
    DgJoinRoomRequest request;
    memset(&request, 0, sizeof(request));
    snprintf(request.code, sizeof(request.code), "%s", code);
    uint8_t payload[32];
    size_t payload_length = 0u;
    result = dg_protocol_encode_join_room(payload, sizeof(payload), &payload_length, &request);
    return result == TG_OK
        ? dg_tcp_queue_frame(gateway, DG_MSG_C_JOIN_ROOM, request_id, payload, payload_length)
        : result;
}

static TgResult dg_tcp_configure_room_impl(
    void *state, uint64_t request_id, const DgConfigureRoomRequest *config, DgEventQueue *events
)
{
    DgTcpGateway *gateway = state;
    TgResult result = dg_tcp_require_ready(gateway, request_id, events);
    if (result != TG_OK || gateway->phase != DG_TCP_READY) return result;
    if (config == NULL) return TG_ERR_INVALID;
    DgConfigureRoomRequest request = *config;
    request.room_id = gateway->room_id;
    uint8_t payload[512];
    size_t payload_length = 0u;
    result = dg_protocol_encode_configure_room(payload, sizeof(payload), &payload_length, &request);
    return result == TG_OK
        ? dg_tcp_queue_frame(gateway, DG_MSG_C_CONFIGURE_ROOM, request_id, payload, payload_length)
        : result;
}

static TgResult dg_tcp_kick_player_impl(
    void *state, uint64_t request_id, uint64_t target_participant_id, DgEventQueue *events
)
{
    DgTcpGateway *gateway = state;
    TgResult result = dg_tcp_require_ready(gateway, request_id, events);
    if (result != TG_OK || gateway->phase != DG_TCP_READY) return result;
    DgKickPlayerRequest request = {gateway->room_id, target_participant_id};
    uint8_t payload[32];
    size_t payload_length = 0u;
    result = dg_protocol_encode_kick_player(payload, sizeof(payload), &payload_length, &request);
    return result == TG_OK
        ? dg_tcp_queue_frame(gateway, DG_MSG_C_KICK_PLAYER, request_id, payload, payload_length)
        : result;
}

static TgResult dg_tcp_leave_room_impl(void *state, uint64_t request_id, DgEventQueue *events)
{
    DgTcpGateway *gateway = state;
    TgResult result = dg_tcp_require_ready(gateway, request_id, events);
    if (result != TG_OK || gateway->phase != DG_TCP_READY) return result;
    DgRoomCommandRequest request = {gateway->room_id};
    uint8_t payload[16];
    size_t payload_length = 0u;
    result = dg_protocol_encode_room_command(payload, sizeof(payload), &payload_length, &request);
    return result == TG_OK
        ? dg_tcp_queue_frame(gateway, DG_MSG_C_LEAVE_ROOM, request_id, payload, payload_length)
        : result;
}

static TgResult dg_tcp_end_game_impl(void *state, uint64_t request_id, DgEventQueue *events)
{
    DgTcpGateway *gateway = state;
    TgResult result = dg_tcp_require_ready(gateway, request_id, events);
    if (result != TG_OK || gateway->phase != DG_TCP_READY) return result;
    DgRoomCommandRequest request = {gateway->room_id};
    uint8_t payload[16];
    size_t payload_length = 0u;
    result = dg_protocol_encode_room_command(payload, sizeof(payload), &payload_length, &request);
    return result == TG_OK
        ? dg_tcp_queue_frame(gateway, DG_MSG_C_END_GAME, request_id, payload, payload_length)
        : result;
}

static TgResult dg_tcp_start_impl(void *state, uint64_t request_id, DgEventQueue *events)
{
    DgTcpGateway *gateway = state;
    TgResult result = dg_tcp_require_ready(gateway, request_id, events);
    if (result != TG_OK || gateway->phase != DG_TCP_READY) return result;
    DgRoomCommandRequest request = {gateway->room_id};
    uint8_t payload[16];
    size_t payload_length = 0u;
    result = dg_protocol_encode_room_command(payload, sizeof(payload), &payload_length, &request);
    return result == TG_OK
        ? dg_tcp_queue_frame(gateway, DG_MSG_C_START_GAME, request_id, payload, payload_length)
        : result;
}

static TgResult dg_tcp_draw_impl(
    void *state,
    uint64_t request_id,
    const DgDrawOperation *operation,
    DgEventQueue *events
)
{
    DgTcpGateway *gateway = state;
    TgResult result = dg_tcp_require_ready(gateway, request_id, events);
    if (result != TG_OK || gateway->phase != DG_TCP_READY) return result;
    if (operation == NULL) return TG_ERR_INVALID;
    DgDrawRequest request;
    memset(&request, 0, sizeof(request));
    request.room_id = gateway->room_id;
    request.operation = *operation;
    uint8_t payload[1024];
    size_t payload_length = 0u;
    result = dg_protocol_encode_draw(payload, sizeof(payload), &payload_length, &request);
    return result == TG_OK
        ? dg_tcp_queue_frame(gateway, DG_MSG_C_DRAW_OPERATION, request_id, payload, payload_length)
        : result;
}

static TgResult dg_tcp_guess_impl(
    void *state, uint64_t request_id, const char *guess, DgEventQueue *events
)
{
    DgTcpGateway *gateway = state;
    TgResult result = dg_tcp_require_ready(gateway, request_id, events);
    if (result != TG_OK || gateway->phase != DG_TCP_READY) return result;
    DgGuessRequest request;
    memset(&request, 0, sizeof(request));
    request.room_id = gateway->room_id;
    snprintf(request.guess, sizeof(request.guess), "%s", guess != NULL ? guess : "");
    uint8_t payload[128];
    size_t payload_length = 0u;
    result = dg_protocol_encode_guess(payload, sizeof(payload), &payload_length, &request);
    return result == TG_OK
        ? dg_tcp_queue_frame(gateway, DG_MSG_C_SUBMIT_GUESS, request_id, payload, payload_length)
        : result;
}

static const DgOnlineGatewayOps DG_TCP_OPS = {
    .poll = dg_tcp_poll_impl,
    .connect = dg_tcp_connect_impl,
    .create_room = dg_tcp_create_room_impl,
    .list_rooms = dg_tcp_list_rooms_impl,
    .join_room = dg_tcp_join_room_impl,
    .start_room = dg_tcp_start_impl,
    .configure_room = dg_tcp_configure_room_impl,
    .kick_player = dg_tcp_kick_player_impl,
    .leave_room = dg_tcp_leave_room_impl,
    .end_game = dg_tcp_end_game_impl,
    .draw = dg_tcp_draw_impl,
    .guess = dg_tcp_guess_impl
};

TgResult dg_tcp_gateway_init(DgTcpGateway *gateway, const char *host, uint16_t port)
{
    if (gateway == NULL || host == NULL || host[0] == '\0' || port == 0u) {
        return TG_ERR_INVALID;
    }
    memset(gateway, 0, sizeof(*gateway));
    gateway->socket_fd = -1;
    int written = snprintf(gateway->host, sizeof(gateway->host), "%s", host);
    if (written < 0 || (size_t)written >= sizeof(gateway->host)) {
        return TG_ERR_INVALID;
    }
    gateway->port = port;
    gateway->input = malloc(DG_TCP_INPUT_CAPACITY);
    gateway->output = malloc(DG_TCP_OUTPUT_CAPACITY);
    if (gateway->input == NULL || gateway->output == NULL) {
        dg_tcp_gateway_destroy(gateway);
        return TG_ERR_NOMEM;
    }
    return TG_OK;
}

void dg_tcp_gateway_destroy(DgTcpGateway *gateway)
{
    if (gateway == NULL) {
        return;
    }
    dg_tcp_close_socket(gateway);
    free(gateway->input);
    free(gateway->output);
    memset(gateway, 0, sizeof(*gateway));
    gateway->socket_fd = -1;
}

DgOnlineGateway dg_tcp_gateway_port(DgTcpGateway *gateway)
{
    return (DgOnlineGateway){&DG_TCP_OPS, gateway};
}
