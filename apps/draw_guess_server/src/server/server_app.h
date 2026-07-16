#ifndef DRAW_GUESS_SERVER_SERVER_APP_H
#define DRAW_GUESS_SERVER_SERVER_APP_H

#include <signal.h>

#include "server/room_manager.h"

#define DG_SERVER_CONNECTION_MAX 32u
#define DG_SERVER_INPUT_CAPACITY (DG_PROTOCOL_HEADER_SIZE + DG_PROTOCOL_PAYLOAD_MAX)
#define DG_SERVER_OUTPUT_CAPACITY ((DG_PROTOCOL_HEADER_SIZE + DG_PROTOCOL_PAYLOAD_MAX) * 2u)

typedef enum DgServerConnectionPhase {
    DG_SERVER_CONNECTION_WAIT_HELLO = 0,
    DG_SERVER_CONNECTION_READY
} DgServerConnectionPhase;

typedef struct DgServerConnection {
    bool active;
    bool close_requested;
    int socket_fd;
    uint64_t connection_id;
    uint64_t account_id;
    DgServerConnectionPhase phase;
    char display_name[32];
    uint64_t room_id;
    uint64_t participant_id;
    uint8_t input[DG_SERVER_INPUT_CAPACITY];
    size_t input_length;
    uint8_t output[DG_SERVER_OUTPUT_CAPACITY];
    size_t output_length;
} DgServerConnection;

typedef struct DgServerApp {
    int listener_fd;
    uint16_t bound_port;
    uint64_t next_connection_id;
    DgServerConnection connections[DG_SERVER_CONNECTION_MAX];
    DgRoomManager rooms;
    bool running;
} DgServerApp;

TgResult dg_server_app_init(DgServerApp *app, const char *bind_address, uint16_t port);
void dg_server_app_destroy(DgServerApp *app);
TgResult dg_server_app_tick(DgServerApp *app, int timeout_ms);
TgResult dg_server_app_run(DgServerApp *app, const volatile sig_atomic_t *stop_requested);

#endif
