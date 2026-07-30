#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "server/server_app.h"

static volatile sig_atomic_t g_stop_requested;

static void dg_server_signal_handler(int signal_number)
{
    (void)signal_number;
    g_stop_requested = 1;
}

static void dg_server_usage(const char *program)
{
    printf("Usage: %s [--bind IPv4] [--port 1-65535] [--self-test]\n", program);
}

static bool dg_parse_port(const char *text, uint16_t *port)
{
    if (text == NULL || port == NULL) {
        return false;
    }
    errno = 0;
    char *end = NULL;
    unsigned long value = strtoul(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || value == 0u || value > UINT16_MAX) {
        return false;
    }
    *port = (uint16_t)value;
    return true;
}

static int dg_server_self_test(void)
{
    DgRoomManager manager;
    dg_room_manager_init(&manager);
    if (manager.next_room_id == 0u) {
        fprintf(stderr, "server self-test: room manager initialization failed\n");
        return 1;
    }

    DgCreateRoomRequest request;
    memset(&request, 0, sizeof(request));
    snprintf(request.room_name, sizeof(request.room_name), "server test");
    request.min_players = 1u;
    request.max_players = 4u;
    request.mode = DG_ROOM_MODE_GUESS;
    request.canvas_width = 12u;
    request.canvas_height = 6u;
    snprintf(request.allowed_glyphs, sizeof(request.allowed_glyphs), " #.");
    snprintf(request.prompt, sizeof(request.prompt), "cat");
    DgRoomBinding binding;
    DgRoomSnapshot snapshot;
    memset(&snapshot, 0, sizeof(snapshot));
    TgResult result = dg_room_manager_create(
        &manager,
        &request,
        1u,
        "self-test",
        1u,
        &binding,
        &snapshot
    );
    bool valid = result == TG_OK && binding.room_id != 0u && binding.participant_id != 0u &&
        snapshot.self_participant_id == binding.participant_id && manager.active_room_count == 1u;
    dg_room_snapshot_destroy(&snapshot);
    dg_room_manager_destroy(&manager);
    if (!valid) {
        fprintf(stderr, "server self-test: room manager validation failed\n");
        return 1;
    }
    printf("[PASS] room manager self-test\n");
    return 0;
}

static void dg_server_self_test_timeout_callback(void *context, const DgRoom *room, const DgRoomEffectList *effects)
{
    (void)room;
    bool *fired = context;
    for (size_t i = 0u; i < effects->count; ++i) {
        if (effects->items[i].type == DG_ROOM_EFFECT_BROADCAST) {
            *fired = true;
        }
    }
}

static int dg_server_self_test_relay_lifecycle(void)
{
    DgRoomManager manager;
    dg_room_manager_init(&manager);

    DgCreateRoomRequest request;
    memset(&request, 0, sizeof(request));
    snprintf(request.room_name, sizeof(request.room_name), "relay test");
    request.min_players = 1u;
    request.max_players = 4u;
    request.is_public = true;
    request.mode = DG_ROOM_MODE_RELAY;
    request.max_drawing_submit_seconds = 60u;
    request.max_prompt_submit_seconds = 30u;

    DgRoomBinding binding;
    DgRoomSnapshot snapshot;
    memset(&snapshot, 0, sizeof(snapshot));
    TgResult result = dg_room_manager_create(&manager, &request, 1u, "host", 1u, &binding, &snapshot);
    bool valid = result == TG_OK && snapshot.code[0] != '\0';
    dg_room_snapshot_destroy(&snapshot);

    DgRoom *room = valid ? dg_room_manager_find(&manager, binding.room_id) : NULL;
    valid = valid && room != NULL;

    char code[8];
    if (valid) {
        memcpy(code, room->code, sizeof(code));
        DgRoomListEntry entries[4];
        size_t count = dg_room_manager_list_public(&manager, entries, 4u);
        valid = count == 1u && strcmp(entries[0].code, code) == 0;
        valid = valid && dg_room_manager_find_by_code(&manager, code) == room;
    }

    uint64_t joiner_id = 0u;
    if (valid) {
        DgRoomEvent join;
        memset(&join, 0, sizeof(join));
        join.type = DG_ROOM_EVENT_PLAYER_JOIN;
        join.data.join.account_id = 2u;
        snprintf(join.data.join.display_name, sizeof(join.data.join.display_name), "guest");
        DgRoomEffectList effects;
        valid = dg_room_manager_submit(&manager, binding.room_id, &join, 0u, &effects) == TG_OK &&
            effects.count == 1u && effects.items[0].type == DG_ROOM_EFFECT_BROADCAST;
        if (valid) {
            joiner_id = effects.items[0].participant_id;
        }
    }

    if (valid) {
        DgRoomEvent kick;
        memset(&kick, 0, sizeof(kick));
        kick.type = DG_ROOM_EVENT_KICK_PLAYER;
        kick.participant_id = binding.participant_id;
        kick.data.kick_target_id = joiner_id;
        DgRoomEffectList effects;
        valid = dg_room_manager_submit(&manager, binding.room_id, &kick, 0u, &effects) == TG_OK &&
            effects.count == 1u && effects.items[0].type == DG_ROOM_EFFECT_BROADCAST &&
            effects.items[0].removed_player;
    }

    if (valid) {
        DgRoomEvent start;
        memset(&start, 0, sizeof(start));
        start.type = DG_ROOM_EVENT_START_REQUEST;
        start.participant_id = binding.participant_id;
        DgRoomEffectList effects;
        /* only the owner remains after the kick; min_players == 1 lets it start solo */
        valid = dg_room_manager_submit(&manager, binding.room_id, &start, 0u, &effects) == TG_OK &&
            effects.count == 1u && effects.items[0].type == DG_ROOM_EFFECT_BROADCAST;
    }

    bool timeout_fired = false;
    if (valid) {
        /* now_ms = UINT64_MAX guarantees the deadline START_REQUEST just set has elapsed */
        dg_room_manager_tick(&manager, UINT64_MAX, dg_server_self_test_timeout_callback, &timeout_fired);
        valid = timeout_fired;
    }

    if (valid) {
        DgRoomEvent end_game;
        memset(&end_game, 0, sizeof(end_game));
        end_game.type = DG_ROOM_EVENT_END_GAME;
        end_game.participant_id = binding.participant_id;
        DgRoomEffectList effects;
        valid = dg_room_manager_submit(&manager, binding.room_id, &end_game, 0u, &effects) == TG_OK &&
            effects.count == 1u && effects.items[0].type == DG_ROOM_EFFECT_BROADCAST;
        const DgRoom *ended = valid ? dg_room_manager_find_const(&manager, binding.room_id) : NULL;
        valid = valid && ended != NULL && ended->phase == DG_ROOM_WAITING;
    }

    dg_room_manager_destroy(&manager);
    if (!valid) {
        fprintf(stderr, "server self-test: relay room lifecycle validation failed\n");
        return 1;
    }
    printf("[PASS] relay room lifecycle self-test (code, list, join, kick, timeout, end-game)\n");
    return 0;
}

int main(int argc, char **argv)
{
    const char *bind_address = "127.0.0.1";
    uint16_t port = 7777u;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--self-test") == 0) {
            int status = dg_server_self_test();
            status |= dg_server_self_test_relay_lifecycle();
            return status;
        }
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            dg_server_usage(argv[0]);
            return 0;
        }
        if (strcmp(argv[i], "--bind") == 0 && i + 1 < argc) {
            bind_address = argv[++i];
            continue;
        }
        if (strcmp(argv[i], "--port") == 0 && i + 1 < argc && dg_parse_port(argv[i + 1], &port)) {
            ++i;
            continue;
        }
        dg_server_usage(argv[0]);
        return 2;
    }

    signal(SIGINT, dg_server_signal_handler);
    signal(SIGTERM, dg_server_signal_handler);
    signal(SIGPIPE, SIG_IGN);

    DgServerApp *app = calloc(1u, sizeof(*app));
    if (app == NULL) {
        fprintf(stderr, "failed to allocate server state\n");
        return 1;
    }
    TgResult result = dg_server_app_init(app, bind_address, port);
    if (result != TG_OK) {
        fprintf(stderr, "failed to listen on %s:%u\n", bind_address, (unsigned)port);
        free(app);
        return 1;
    }
    printf("draw_guess_server listening on %s:%u\n", bind_address, (unsigned)app->bound_port);
    fflush(stdout);
    result = dg_server_app_run(app, &g_stop_requested);
    dg_server_app_destroy(app);
    free(app);
    return result == TG_OK ? 0 : 1;
}
