#ifndef DRAW_GUESS_CLIENT_GATEWAY_H
#define DRAW_GUESS_CLIENT_GATEWAY_H

#include "client/messages.h"

typedef struct DgOnlineGatewayOps {
    TgResult (*poll)(void *state, DgEventQueue *events);
    TgResult (*connect)(void *state, uint64_t request_id, DgEventQueue *events);
    TgResult (*create_room)(void *state, uint64_t request_id, DgEventQueue *events);
    TgResult (*set_ready)(void *state, uint64_t request_id, bool ready, DgEventQueue *events);
    TgResult (*start_room)(void *state, uint64_t request_id, DgEventQueue *events);
    TgResult (*draw)(
        void *state,
        uint64_t request_id,
        const DgDrawOperation *operation,
        DgEventQueue *events
    );
    TgResult (*guess)(
        void *state,
        uint64_t request_id,
        const char *guess,
        DgEventQueue *events
    );
} DgOnlineGatewayOps;

typedef struct DgOnlineGateway {
    const DgOnlineGatewayOps *ops;
    void *state;
} DgOnlineGateway;

TgResult dg_gateway_poll(DgOnlineGateway gateway, DgEventQueue *events);
TgResult dg_gateway_connect(DgOnlineGateway gateway, uint64_t request_id, DgEventQueue *events);
TgResult dg_gateway_create_room(DgOnlineGateway gateway, uint64_t request_id, DgEventQueue *events);
TgResult dg_gateway_set_ready(
    DgOnlineGateway gateway,
    uint64_t request_id,
    bool ready,
    DgEventQueue *events
);
TgResult dg_gateway_start_room(DgOnlineGateway gateway, uint64_t request_id, DgEventQueue *events);
TgResult dg_gateway_draw(
    DgOnlineGateway gateway,
    uint64_t request_id,
    const DgDrawOperation *operation,
    DgEventQueue *events
);
TgResult dg_gateway_guess(
    DgOnlineGateway gateway,
    uint64_t request_id,
    const char *guess,
    DgEventQueue *events
);

#endif
