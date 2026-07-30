#include "client/gateway.h"

static bool dg_gateway_valid(DgOnlineGateway gateway)
{
    return gateway.ops != NULL && gateway.state != NULL;
}

TgResult dg_gateway_poll(DgOnlineGateway gateway, DgEventQueue *events)
{
    if (!dg_gateway_valid(gateway) || gateway.ops->poll == NULL) {
        return TG_ERR_UNSUPPORTED;
    }
    return gateway.ops->poll(gateway.state, events);
}

TgResult dg_gateway_connect(DgOnlineGateway gateway, uint64_t request_id, DgEventQueue *events)
{
    if (!dg_gateway_valid(gateway) || gateway.ops->connect == NULL) {
        return TG_ERR_UNSUPPORTED;
    }
    return gateway.ops->connect(gateway.state, request_id, events);
}

TgResult dg_gateway_create_room(DgOnlineGateway gateway, uint64_t request_id, DgEventQueue *events)
{
    if (!dg_gateway_valid(gateway) || gateway.ops->create_room == NULL) {
        return TG_ERR_UNSUPPORTED;
    }
    return gateway.ops->create_room(gateway.state, request_id, events);
}

TgResult dg_gateway_list_rooms(DgOnlineGateway gateway, uint64_t request_id, DgEventQueue *events)
{
    if (!dg_gateway_valid(gateway) || gateway.ops->list_rooms == NULL) {
        return TG_ERR_UNSUPPORTED;
    }
    return gateway.ops->list_rooms(gateway.state, request_id, events);
}

TgResult dg_gateway_join_room(
    DgOnlineGateway gateway,
    uint64_t request_id,
    const char *code,
    DgEventQueue *events
)
{
    if (!dg_gateway_valid(gateway) || gateway.ops->join_room == NULL) {
        return TG_ERR_UNSUPPORTED;
    }
    return gateway.ops->join_room(gateway.state, request_id, code, events);
}

TgResult dg_gateway_start_room(DgOnlineGateway gateway, uint64_t request_id, DgEventQueue *events)
{
    if (!dg_gateway_valid(gateway) || gateway.ops->start_room == NULL) {
        return TG_ERR_UNSUPPORTED;
    }
    return gateway.ops->start_room(gateway.state, request_id, events);
}

TgResult dg_gateway_configure_room(
    DgOnlineGateway gateway,
    uint64_t request_id,
    const DgConfigureRoomRequest *config,
    DgEventQueue *events
)
{
    if (!dg_gateway_valid(gateway) || gateway.ops->configure_room == NULL) {
        return TG_ERR_UNSUPPORTED;
    }
    return gateway.ops->configure_room(gateway.state, request_id, config, events);
}

TgResult dg_gateway_kick_player(
    DgOnlineGateway gateway,
    uint64_t request_id,
    uint64_t target_participant_id,
    DgEventQueue *events
)
{
    if (!dg_gateway_valid(gateway) || gateway.ops->kick_player == NULL) {
        return TG_ERR_UNSUPPORTED;
    }
    return gateway.ops->kick_player(gateway.state, request_id, target_participant_id, events);
}

TgResult dg_gateway_leave_room(DgOnlineGateway gateway, uint64_t request_id, DgEventQueue *events)
{
    if (!dg_gateway_valid(gateway) || gateway.ops->leave_room == NULL) {
        return TG_ERR_UNSUPPORTED;
    }
    return gateway.ops->leave_room(gateway.state, request_id, events);
}

TgResult dg_gateway_end_game(DgOnlineGateway gateway, uint64_t request_id, DgEventQueue *events)
{
    if (!dg_gateway_valid(gateway) || gateway.ops->end_game == NULL) {
        return TG_ERR_UNSUPPORTED;
    }
    return gateway.ops->end_game(gateway.state, request_id, events);
}

TgResult dg_gateway_draw(
    DgOnlineGateway gateway,
    uint64_t request_id,
    const DgDrawOperation *operation,
    DgEventQueue *events
)
{
    if (!dg_gateway_valid(gateway) || gateway.ops->draw == NULL) {
        return TG_ERR_UNSUPPORTED;
    }
    return gateway.ops->draw(gateway.state, request_id, operation, events);
}

TgResult dg_gateway_guess(
    DgOnlineGateway gateway,
    uint64_t request_id,
    const char *guess,
    DgEventQueue *events
)
{
    if (!dg_gateway_valid(gateway) || gateway.ops->guess == NULL) {
        return TG_ERR_UNSUPPORTED;
    }
    return gateway.ops->guess(gateway.state, request_id, guess, events);
}
