#ifndef DRAW_GUESS_CLIENT_GATEWAY_H
#define DRAW_GUESS_CLIENT_GATEWAY_H

#include "client/messages.h"

typedef struct DgOnlineGatewayOps {
    TgResult (*poll)(void *state, DgEventQueue *events);
    TgResult (*connect)(void *state, uint64_t request_id, DgEventQueue *events);
    TgResult (*create_room)(void *state, uint64_t request_id, DgEventQueue *events);
    TgResult (*list_rooms)(void *state, uint64_t request_id, DgEventQueue *events);
    TgResult (*join_room)(
        void *state,
        uint64_t request_id,
        const char *code,
        DgEventQueue *events
    );
    TgResult (*start_room)(void *state, uint64_t request_id, DgEventQueue *events);
    TgResult (*configure_room)(
        void *state,
        uint64_t request_id,
        const DgConfigureRoomRequest *config,
        DgEventQueue *events
    );
    TgResult (*kick_player)(
        void *state,
        uint64_t request_id,
        uint64_t target_participant_id,
        DgEventQueue *events
    );
    TgResult (*leave_room)(void *state, uint64_t request_id, DgEventQueue *events);
    TgResult (*end_game)(void *state, uint64_t request_id, DgEventQueue *events);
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
TgResult dg_gateway_list_rooms(DgOnlineGateway gateway, uint64_t request_id, DgEventQueue *events);
TgResult dg_gateway_join_room(
    DgOnlineGateway gateway,
    uint64_t request_id,
    const char *code,
    DgEventQueue *events
);
TgResult dg_gateway_start_room(DgOnlineGateway gateway, uint64_t request_id, DgEventQueue *events);
TgResult dg_gateway_configure_room(
    DgOnlineGateway gateway,
    uint64_t request_id,
    const DgConfigureRoomRequest *config,
    DgEventQueue *events
);
TgResult dg_gateway_kick_player(
    DgOnlineGateway gateway,
    uint64_t request_id,
    uint64_t target_participant_id,
    DgEventQueue *events
);
TgResult dg_gateway_leave_room(DgOnlineGateway gateway, uint64_t request_id, DgEventQueue *events);
TgResult dg_gateway_end_game(DgOnlineGateway gateway, uint64_t request_id, DgEventQueue *events);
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
