#ifndef DRAW_GUESS_ADAPTERS_LOOPBACK_GATEWAY_H
#define DRAW_GUESS_ADAPTERS_LOOPBACK_GATEWAY_H

#include "client/gateway.h"
#include <draw_room/room.h>

typedef struct DgLoopbackGateway {
    bool connected;
    uint64_t connection_generation;
    uint64_t self_participant_id;
    bool room_initialized;
    DgRoom room;
} DgLoopbackGateway;

void dg_loopback_gateway_init(DgLoopbackGateway *gateway);
void dg_loopback_gateway_destroy(DgLoopbackGateway *gateway);
DgOnlineGateway dg_loopback_gateway_port(DgLoopbackGateway *gateway);

#endif
