#define _POSIX_C_SOURCE 200809L

#include "testing/self_test.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "adapters/loopback_gateway.h"
#include "adapters/tcp_gateway.h"
#include "client/client_app.h"
#include <draw_protocol/protocol.h>
#include <draw_room/room.h>

typedef bool (*DgTestFn)(void);

typedef struct DgTestCase {
    const char *name;
    DgTestFn run;
} DgTestCase;

#define DG_CHECK(condition) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "    check failed at %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            return false; \
        } \
    } while (0)

static bool dg_test_protocol_header(void)
{
    DgProtocolHeader expected = {
        .magic = DG_PROTOCOL_MAGIC,
        .protocol_version = DG_PROTOCOL_VERSION,
        .message_type = DG_MSG_C_DRAW_OPERATION,
        .payload_length = 37u,
        .request_id = UINT64_C(0x0102030405060708)
    };
    uint8_t encoded[DG_PROTOCOL_HEADER_SIZE];
    DG_CHECK(dg_protocol_encode_header(encoded, &expected) == TG_OK);

    DgProtocolHeader actual;
    DG_CHECK(dg_protocol_decode_header(&actual, encoded) == TG_OK);
    DG_CHECK(actual.magic == expected.magic);
    DG_CHECK(actual.protocol_version == expected.protocol_version);
    DG_CHECK(actual.message_type == expected.message_type);
    DG_CHECK(actual.payload_length == expected.payload_length);
    DG_CHECK(actual.request_id == expected.request_id);

    encoded[0] = 0u;
    DG_CHECK(dg_protocol_decode_header(&actual, encoded) == TG_ERR_INVALID);
    return true;
}

static bool dg_test_canvas_operation_is_atomic(void)
{
    DgCanvas canvas = {0};
    DG_CHECK(dg_canvas_init(&canvas, 4u, 4u) == TG_OK);

    DgDrawOperation valid;
    memset(&valid, 0, sizeof(valid));
    valid.client_operation_id = 1u;
    valid.expected_canvas_revision = canvas.revision;
    valid.patch_count = 1u;
    valid.patches[0] = (DgDrawPatch){1u, 1u, {'#', 2u}};
    DG_CHECK(dg_canvas_apply_operation(&canvas, &valid, " #.") == DG_DRAW_ACCEPTED);
    DG_CHECK(canvas.revision == 1u);
    DG_CHECK(dg_canvas_cell(&canvas, 1u, 1u)->glyph == '#');

    DgDrawOperation invalid;
    memset(&invalid, 0, sizeof(invalid));
    invalid.client_operation_id = 2u;
    invalid.expected_canvas_revision = canvas.revision;
    invalid.patch_count = 2u;
    invalid.patches[0] = (DgDrawPatch){2u, 2u, {'.', 1u}};
    invalid.patches[1] = (DgDrawPatch){9u, 9u, {'#', 1u}};
    DG_CHECK(dg_canvas_apply_operation(&canvas, &invalid, " #.") == DG_DRAW_REJECT_BOUNDS);
    DG_CHECK(canvas.revision == 1u);
    DG_CHECK(dg_canvas_cell(&canvas, 2u, 2u)->glyph == ' ');

    dg_canvas_destroy(&canvas);
    return true;
}

static uint64_t dg_test_join_player(DgRoom *room, uint64_t account_id, const char *name)
{
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_PLAYER_JOIN;
    event.data.join.account_id = account_id;
    snprintf(event.data.join.display_name, sizeof(event.data.join.display_name), "%s", name);
    DgRoomEffectList effects;
    if (dg_room_apply_event(room, &event, &effects) != TG_OK || effects.count != 1u) {
        return 0u;
    }
    return effects.items[0].participant_id;
}

static bool dg_test_room_state_machine(void)
{
    DgRoomConfig config;
    memset(&config, 0, sizeof(config));
    snprintf(config.room_name, sizeof(config.room_name), "test room");
    config.min_players = 2u;
    config.max_players = 4u;
    config.mode = DG_ROOM_MODE_GUESS;
    config.canvas_width = 8u;
    config.canvas_height = 4u;
    snprintf(config.allowed_glyphs, sizeof(config.allowed_glyphs), " #.");
    snprintf(config.prompt, sizeof(config.prompt), "cat");

    DgRoom room;
    DG_CHECK(dg_room_init(&room, 42u, &config) == TG_OK);
    uint64_t owner = dg_test_join_player(&room, 10u, "owner");
    uint64_t guesser = dg_test_join_player(&room, 11u, "guesser");
    DG_CHECK(owner != 0u && guesser != 0u);

    DgRoomEvent event;
    DgRoomEffectList effects;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_START_REQUEST;
    event.participant_id = owner;
    DG_CHECK(dg_room_apply_event(&room, &event, &effects) == TG_OK);
    DG_CHECK(room.phase == DG_ROOM_GUESS_DRAWING);
    DG_CHECK(room.drawer_participant_id == owner);

    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_DRAW_OPERATION;
    event.participant_id = guesser;
    event.data.draw.expected_canvas_revision = room.canvas.revision;
    event.data.draw.patch_count = 1u;
    event.data.draw.patches[0] = (DgDrawPatch){0u, 0u, {'#', 1u}};
    uint64_t revision_before = room.canvas.revision;
    DG_CHECK(dg_room_apply_event(&room, &event, &effects) == TG_OK);
    DG_CHECK(effects.items[0].type == DG_ROOM_EFFECT_REJECT);
    DG_CHECK(room.canvas.revision == revision_before);

    event.participant_id = owner;
    DG_CHECK(dg_room_apply_event(&room, &event, &effects) == TG_OK);
    DG_CHECK(effects.items[0].type == DG_ROOM_EFFECT_BROADCAST);
    DG_CHECK(room.canvas.revision == revision_before + 1u);

    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_GUESS_SUBMITTED;
    event.participant_id = guesser;
    snprintf(event.data.guess, sizeof(event.data.guess), "cat");
    DG_CHECK(dg_room_apply_event(&room, &event, &effects) == TG_OK);
    DG_CHECK(room.phase == DG_ROOM_GUESS_ROUND_RESULT);

    dg_room_destroy(&room);
    return true;
}

static bool dg_test_client_vertical_slice(void)
{
    DgLoopbackGateway loopback;
    dg_loopback_gateway_init(&loopback);
    DgClientApp app;
    DG_CHECK(dg_client_app_init(
        &app,
        80u,
        24u,
        dg_loopback_gateway_port(&loopback)
    ) == TG_OK);

    DgInputFrame input;
    memset(&input, 0, sizeof(input));
    input.requested_page = DG_PAGE_LOCAL_CANVAS;
    input.move_x = 1;
    input.draw = true;
    DG_CHECK(dg_client_app_frame(&app, &input) == TG_OK);
    DG_CHECK(app.active_slot == DG_PAGE_LOCAL_CANVAS);
    DG_CHECK(app.offline.canvas.revision == 1u);
    DG_CHECK(dg_canvas_cell(&app.offline.canvas, 1u, 0u)->glyph == '#');

    memset(&input, 0, sizeof(input));
    input.requested_page = DG_PAGE_LOBBY;
    input.connect = true;
    DG_CHECK(dg_client_app_frame(&app, &input) == TG_OK);
    DG_CHECK(app.online.connection_phase == DG_ONLINE_CONNECTED);

    memset(&input, 0, sizeof(input));
    input.requested_page = -1;
    input.create_room = true;
    DG_CHECK(dg_client_app_frame(&app, &input) == TG_OK);
    DG_CHECK(app.online.has_room);
    DG_CHECK(app.online.room.phase == DG_ROOM_WAITING);

    memset(&input, 0, sizeof(input));
    input.requested_page = DG_PAGE_ROOM;
    DG_CHECK(dg_client_app_frame(&app, &input) == TG_OK);

    memset(&input, 0, sizeof(input));
    input.requested_page = -1;
    input.start = true;
    DG_CHECK(dg_client_app_frame(&app, &input) == TG_OK);
    DG_CHECK(app.online.room.phase == DG_ROOM_GUESS_DRAWING);

    uint64_t revision_before = app.online.room.canvas.revision;
    memset(&input, 0, sizeof(input));
    input.requested_page = -1;
    input.draw = true;
    DG_CHECK(dg_client_app_frame(&app, &input) == TG_OK);
    DG_CHECK(app.online.room.canvas.revision == revision_before + 1u);

    memset(&input, 0, sizeof(input));
    input.requested_page = DG_PAGE_LOCAL_CANVAS;
    DG_CHECK(dg_client_app_frame(&app, &input) == TG_OK);
    DG_CHECK(app.online.connection_phase == DG_ONLINE_CONNECTED);
    DG_CHECK(app.online.has_room);

    DgRoomDelta gap;
    memset(&gap, 0, sizeof(gap));
    gap.room_id = app.online.room.room_id;
    gap.room_seq = app.online.room.room_seq + 2u;
    gap.phase = app.online.room.phase;
    gap.canvas_revision = app.online.room.canvas.revision;
    DgClientEvent event;
    memset(&event, 0, sizeof(event));
    event.domain = DG_EVENT_ONLINE;
    event.type = DG_EVENT_ROOM_DELTA;
    event.generation = app.online.connection_generation;
    event.payload = &gap;
    DG_CHECK(dg_client_app_reduce_event(&app, &event) != TG_OK);
    DG_CHECK(app.online.needs_snapshot);

    dg_client_app_destroy(&app);
    dg_loopback_gateway_destroy(&loopback);
    return true;
}

int dg_self_test_run(void)
{
    const DgTestCase tests[] = {
        {"protocol header round-trip", dg_test_protocol_header},
        {"atomic canvas operation", dg_test_canvas_operation_is_atomic},
        {"authoritative room state machine", dg_test_room_state_machine},
        {"client/loopback vertical slice", dg_test_client_vertical_slice}
    };

    size_t passed = 0u;
    for (size_t i = 0u; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        bool ok = tests[i].run();
        printf("[%s] %s\n", ok ? "PASS" : "FAIL", tests[i].name);
        if (!ok) {
            return 1;
        }
        ++passed;
    }
    printf("%zu/%zu architecture checks passed\n", passed, sizeof(tests) / sizeof(tests[0]));
    return 0;
}

static void dg_test_wait_briefly(void)
{
    struct timespec delay = {0, 5000000};
    nanosleep(&delay, NULL);
}

static bool dg_test_drive_until(
    DgClientApp *app,
    bool (*predicate)(const DgClientApp *app, uint64_t argument),
    uint64_t argument
)
{
    for (int attempt = 0; attempt < 400; ++attempt) {
        if (predicate(app, argument)) {
            return true;
        }
        DgInputFrame input;
        memset(&input, 0, sizeof(input));
        input.requested_page = -1;
        (void)dg_client_app_frame(app, &input);
        dg_test_wait_briefly();
    }
    return predicate(app, argument);
}

static bool dg_test_is_connected(const DgClientApp *app, uint64_t argument)
{
    (void)argument;
    return app->online.connection_phase == DG_ONLINE_CONNECTED;
}

static bool dg_test_has_room(const DgClientApp *app, uint64_t argument)
{
    (void)argument;
    return app->online.has_room;
}

static bool dg_test_is_drawing(const DgClientApp *app, uint64_t argument)
{
    (void)argument;
    return app->online.has_room && app->online.room.phase == DG_ROOM_GUESS_DRAWING;
}

static bool dg_test_canvas_revision_reached(const DgClientApp *app, uint64_t revision)
{
    return app->online.has_room && app->online.room.canvas.revision >= revision;
}

static bool dg_test_has_public_room(const DgClientApp *app, uint64_t argument)
{
    (void)argument;
    return app->online.has_room_list && app->online.room_list.entry_count > 0u;
}

static bool dg_test_lost_room(const DgClientApp *app, uint64_t argument)
{
    (void)argument;
    return !app->online.has_room;
}

static bool dg_test_room_waiting(const DgClientApp *app, uint64_t argument)
{
    (void)argument;
    return app->online.has_room && app->online.room.phase == DG_ROOM_WAITING;
}

static bool dg_test_drive_pair_until(
    DgClientApp *waiting,
    DgClientApp *other,
    bool (*predicate)(const DgClientApp *app, uint64_t argument),
    uint64_t argument
)
{
    for (int attempt = 0; attempt < 400; ++attempt) {
        if (predicate(waiting, argument)) {
            return true;
        }
        DgInputFrame input;
        memset(&input, 0, sizeof(input));
        input.requested_page = -1;
        (void)dg_client_app_frame(waiting, &input);
        (void)dg_client_app_frame(other, &input);
        dg_test_wait_briefly();
    }
    return predicate(waiting, argument);
}

int dg_tcp_integration_test_run(const char *host, uint16_t port)
{
    DgTcpGateway tcp;
    TgResult result = dg_tcp_gateway_init(&tcp, host, port);
    if (result != TG_OK) {
        fprintf(stderr, "TCP integration: gateway init failed (%d)\n", result);
        return 1;
    }
    DgClientApp app;
    result = dg_client_app_init(&app, 80u, 24u, dg_tcp_gateway_port(&tcp));
    if (result != TG_OK) {
        dg_tcp_gateway_destroy(&tcp);
        fprintf(stderr, "TCP integration: client init failed (%d)\n", result);
        return 1;
    }

    DgInputFrame input;
    memset(&input, 0, sizeof(input));
    input.requested_page = DG_PAGE_LOBBY;
    input.connect = true;
    (void)dg_client_app_frame(&app, &input);
    bool valid = dg_test_drive_until(&app, dg_test_is_connected, 0u);

    if (valid) {
        memset(&input, 0, sizeof(input));
        input.requested_page = -1;
        input.create_room = true;
        (void)dg_client_app_frame(&app, &input);
        valid = dg_test_drive_until(&app, dg_test_has_room, 0u);
    }
    DgTcpGateway joiner_tcp;
    DgClientApp joiner;
    bool joiner_ready = false;
    if (valid) {
        result = dg_tcp_gateway_init(&joiner_tcp, host, port);
        if (result == TG_OK) {
            result = dg_client_app_init(&joiner, 80u, 24u, dg_tcp_gateway_port(&joiner_tcp));
        }
        valid = result == TG_OK;
        if (valid) {
            joiner_ready = true;
            memset(&input, 0, sizeof(input));
            input.requested_page = DG_PAGE_LOBBY;
            input.connect = true;
            (void)dg_client_app_frame(&joiner, &input);
            valid = dg_test_drive_pair_until(&joiner, &app, dg_test_is_connected, 0u);
        }
    }
    if (valid) {
        memset(&input, 0, sizeof(input));
        input.requested_page = -1;
        input.list_rooms = true;
        (void)dg_client_app_frame(&joiner, &input);
        valid = dg_test_drive_pair_until(&joiner, &app, dg_test_has_public_room, 0u);
    }
    if (valid) {
        memset(&input, 0, sizeof(input));
        input.requested_page = -1;
        input.join_room = true;
        (void)dg_client_app_frame(&joiner, &input);
        valid = dg_test_drive_pair_until(&joiner, &app, dg_test_has_room, 0u);
        valid = valid && joiner.online.room.room_id == app.online.room.room_id;
        valid = valid && joiner.online.self_participant_id != app.online.self_participant_id;
    }
    if (valid) {
        printf("[PASS] TCP list-rooms -> join-room by selection\n");
    } else if (joiner_ready) {
        fprintf(stderr, "TCP integration failed (join flow): %s\n", joiner.status);
    }

    if (valid) {
        memset(&input, 0, sizeof(input));
        input.requested_page = DG_PAGE_ROOM;
        (void)dg_client_app_frame(&app, &input);
        memset(&input, 0, sizeof(input));
        input.requested_page = -1;
        input.kick_cycle = 1;
        input.kick = true;
        (void)dg_client_app_frame(&app, &input);
        valid = dg_test_drive_pair_until(&joiner, &app, dg_test_lost_room, 0u);
        if (valid) {
            printf("[PASS] TCP kick-player removes the target's room membership\n");
        } else {
            fprintf(stderr, "TCP integration failed (kick flow): host=%s joiner=%s\n", app.status, joiner.status);
        }
    }
    if (joiner_ready) {
        dg_client_app_destroy(&joiner);
        dg_tcp_gateway_destroy(&joiner_tcp);
    }

    if (valid) {
        memset(&input, 0, sizeof(input));
        input.requested_page = -1;
        input.toggle_visibility = true;
        input.max_players_delta = -1;
        input.configure_submit = true;
        (void)dg_client_app_frame(&app, &input);
        valid = dg_test_drive_until(&app, dg_test_room_waiting, 0u);
        valid = valid && strstr(app.status, "reject") == NULL;
        if (valid) {
            printf("[PASS] TCP configure-room accepted by the server\n");
        } else {
            fprintf(stderr, "TCP integration failed (configure flow): %s\n", app.status);
        }
    }

    if (valid) {
        memset(&input, 0, sizeof(input));
        input.requested_page = DG_PAGE_ROOM;
        (void)dg_client_app_frame(&app, &input);
        memset(&input, 0, sizeof(input));
        input.requested_page = -1;
        input.start = true;
        (void)dg_client_app_frame(&app, &input);
        valid = dg_test_drive_until(&app, dg_test_is_drawing, 0u);
    }
    if (valid) {
        uint64_t expected_revision = app.online.room.canvas.revision + 1u;
        memset(&input, 0, sizeof(input));
        input.requested_page = -1;
        input.draw = true;
        (void)dg_client_app_frame(&app, &input);
        valid = dg_test_drive_until(&app, dg_test_canvas_revision_reached, expected_revision);
        if (valid) {
            printf("[PASS] TCP hello -> create -> start -> draw\n");
        } else {
            fprintf(stderr, "TCP integration failed (draw flow): %s\n", app.status);
        }
    }
    if (valid) {
        memset(&input, 0, sizeof(input));
        input.requested_page = -1;
        input.end_game = true;
        (void)dg_client_app_frame(&app, &input);
        valid = dg_test_drive_until(&app, dg_test_room_waiting, 0u);
        if (valid) {
            printf("[PASS] TCP end-game returns the room to waiting\n");
        } else {
            fprintf(stderr, "TCP integration failed (end-game flow): %s\n", app.status);
        }
    }
    if (valid) {
        memset(&input, 0, sizeof(input));
        input.requested_page = -1;
        input.leave_room = true;
        (void)dg_client_app_frame(&app, &input);
        valid = dg_test_drive_until(&app, dg_test_lost_room, 0u);
        if (valid) {
            printf("[PASS] TCP leave-room clears local room membership\n");
        } else {
            fprintf(stderr, "TCP integration failed (leave flow): %s\n", app.status);
        }
    }

    dg_client_app_destroy(&app);
    dg_tcp_gateway_destroy(&tcp);
    return valid ? 0 : 1;
}
