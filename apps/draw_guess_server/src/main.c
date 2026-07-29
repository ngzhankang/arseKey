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

int main(int argc, char **argv)
{
    const char *bind_address = "127.0.0.1";
    uint16_t port = 7777u;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--self-test") == 0) {
            return dg_server_self_test();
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
