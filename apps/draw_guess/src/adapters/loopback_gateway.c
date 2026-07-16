#include "adapters/loopback_gateway.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static TgResult dg_loopback_push_event(DgEventQueue *events, DgClientEvent *event)
{
    if (!dg_event_queue_push(events, event)) {
        dg_event_destroy(event);
        return TG_ERR_NOMEM;
    }
    return TG_OK;
}

static TgResult dg_loopback_reject(
    DgLoopbackGateway *gateway,
    uint64_t request_id,
    DgEventQueue *events,
    const char *message,
    uint64_t authoritative_revision
)
{
    DgClientEvent event;
    memset(&event, 0, sizeof(event));
    event.domain = DG_EVENT_ONLINE;
    event.type = DG_EVENT_REQUEST_REJECTED;
    event.request_id = request_id;
    event.generation = gateway->connection_generation;
    event.authoritative_revision = authoritative_revision;
    snprintf(event.message, sizeof(event.message), "%s", message);
    return dg_loopback_push_event(events, &event);
}

static TgResult dg_loopback_push_snapshot(
    DgLoopbackGateway *gateway,
    uint64_t request_id,
    DgEventQueue *events
)
{
    DgRoomSnapshot *snapshot = calloc(1u, sizeof(*snapshot));
    if (snapshot == NULL) {
        return TG_ERR_NOMEM;
    }
    TgResult result = dg_room_build_snapshot(&gateway->room, snapshot);
    if (result != TG_OK) {
        free(snapshot);
        return result;
    }
    snapshot->self_participant_id = gateway->self_participant_id;

    DgClientEvent event;
    memset(&event, 0, sizeof(event));
    event.domain = DG_EVENT_ONLINE;
    event.type = DG_EVENT_ROOM_SNAPSHOT;
    event.request_id = request_id;
    event.generation = gateway->connection_generation;
    event.payload = snapshot;
    event.destroy_payload = dg_room_snapshot_payload_destroy;
    snprintf(event.message, sizeof(event.message), "room snapshot received");
    return dg_loopback_push_event(events, &event);
}

static TgResult dg_loopback_translate_effects(
    DgLoopbackGateway *gateway,
    const DgRoomEffectList *effects,
    DgEventQueue *events
)
{
    for (size_t i = 0u; i < effects->count; ++i) {
        const DgRoomEffect *effect = &effects->items[i];
        if (effect->type == DG_ROOM_EFFECT_REJECT) {
            TgResult result = dg_loopback_reject(
                gateway,
                effect->request_id,
                events,
                effect->description,
                effect->canvas_revision
            );
            if (result != TG_OK) {
                return result;
            }
            continue;
        }
        if (effect->type != DG_ROOM_EFFECT_BROADCAST) {
            continue;
        }

        DgRoomDelta *delta = calloc(1u, sizeof(*delta));
        if (delta == NULL) {
            return TG_ERR_NOMEM;
        }
        delta->room_id = gateway->room.room_id;
        delta->room_seq = effect->room_seq;
        delta->phase = effect->phase;
        delta->owner_participant_id = gateway->room.owner_participant_id;
        delta->drawer_participant_id = gateway->room.drawer_participant_id;
        delta->canvas_revision = effect->canvas_revision;
        delta->participant_id = effect->participant_id;
        delta->has_ready_change = effect->has_ready_change;
        delta->participant_ready = effect->participant_ready;
        delta->has_connection_change = effect->has_connection_change;
        delta->participant_connected = effect->participant_connected;
        delta->clear_canvas = effect->clear_canvas;
        delta->has_draw = effect->has_draw;
        delta->draw = effect->draw;
        snprintf(delta->description, sizeof(delta->description), "%s", effect->description);

        DgClientEvent event;
        memset(&event, 0, sizeof(event));
        event.domain = DG_EVENT_ONLINE;
        event.type = DG_EVENT_ROOM_DELTA;
        event.request_id = effect->request_id;
        event.generation = gateway->connection_generation;
        event.payload = delta;
        event.destroy_payload = free;
        snprintf(event.message, sizeof(event.message), "%s", effect->description);
        TgResult result = dg_loopback_push_event(events, &event);
        if (result != TG_OK) {
            return result;
        }
    }
    return TG_OK;
}

static TgResult dg_loopback_apply(
    DgLoopbackGateway *gateway,
    const DgRoomEvent *room_event,
    DgEventQueue *events
)
{
    DgRoomEffectList effects;
    TgResult result = dg_room_apply_event(&gateway->room, room_event, &effects);
    if (result != TG_OK) {
        return result;
    }
    return dg_loopback_translate_effects(gateway, &effects, events);
}

static TgResult dg_loopback_connect_impl(void *state, uint64_t request_id, DgEventQueue *events)
{
    DgLoopbackGateway *gateway = state;
    if (!gateway->connected) {
        gateway->connected = true;
        ++gateway->connection_generation;
    }

    DgClientEvent event;
    memset(&event, 0, sizeof(event));
    event.domain = DG_EVENT_ONLINE;
    event.type = DG_EVENT_ONLINE_CONNECTED;
    event.request_id = request_id;
    event.generation = gateway->connection_generation;
    snprintf(event.message, sizeof(event.message), "connected through loopback gateway");
    return dg_loopback_push_event(events, &event);
}

static TgResult dg_loopback_poll_impl(void *state, DgEventQueue *events)
{
    (void)state;
    (void)events;
    return TG_OK;
}

static TgResult dg_loopback_create_room_impl(void *state, uint64_t request_id, DgEventQueue *events)
{
    DgLoopbackGateway *gateway = state;
    if (!gateway->connected) {
        return dg_loopback_reject(gateway, request_id, events, "connect before creating a room", 0u);
    }
    if (gateway->room_initialized) {
        return dg_loopback_reject(gateway, request_id, events, "a room is already active", 0u);
    }

    DgRoomRules rules;
    memset(&rules, 0, sizeof(rules));
    rules.canvas_width = 48u;
    rules.canvas_height = 16u;
    rules.min_players = 1u;
    rules.max_players = 8u;
    snprintf(rules.allowed_glyphs, sizeof(rules.allowed_glyphs), " <>/\\|_-.oO#*@+");
    snprintf(rules.prompt, sizeof(rules.prompt), "cat");

    TgResult result = dg_room_init(&gateway->room, 1u, "Architecture Lab", &rules);
    if (result != TG_OK) {
        return result;
    }
    gateway->room_initialized = true;

    DgRoomEvent join;
    memset(&join, 0, sizeof(join));
    join.type = DG_ROOM_EVENT_PLAYER_JOIN;
    join.client_request_id = request_id;
    join.data.join.account_id = 1u;
    snprintf(join.data.join.display_name, sizeof(join.data.join.display_name), "local-player");

    DgRoomEffectList effects;
    result = dg_room_apply_event(&gateway->room, &join, &effects);
    if (result != TG_OK || effects.count == 0u) {
        return result != TG_OK ? result : TG_ERR;
    }
    gateway->self_participant_id = effects.items[0].participant_id;
    return dg_loopback_push_snapshot(gateway, request_id, events);
}

static TgResult dg_loopback_ready_impl(
    void *state,
    uint64_t request_id,
    bool ready,
    DgEventQueue *events
)
{
    DgLoopbackGateway *gateway = state;
    if (!gateway->room_initialized) {
        return dg_loopback_reject(gateway, request_id, events, "create a room first", 0u);
    }
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_PLAYER_READY;
    event.participant_id = gateway->self_participant_id;
    event.client_request_id = request_id;
    event.data.ready = ready;
    return dg_loopback_apply(gateway, &event, events);
}

static TgResult dg_loopback_start_impl(void *state, uint64_t request_id, DgEventQueue *events)
{
    DgLoopbackGateway *gateway = state;
    if (!gateway->room_initialized) {
        return dg_loopback_reject(gateway, request_id, events, "create a room first", 0u);
    }
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_START_REQUEST;
    event.participant_id = gateway->self_participant_id;
    event.client_request_id = request_id;
    return dg_loopback_apply(gateway, &event, events);
}

static TgResult dg_loopback_draw_impl(
    void *state,
    uint64_t request_id,
    const DgDrawOperation *operation,
    DgEventQueue *events
)
{
    DgLoopbackGateway *gateway = state;
    if (!gateway->room_initialized || operation == NULL) {
        return dg_loopback_reject(gateway, request_id, events, "no active room canvas", 0u);
    }
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_DRAW_OPERATION;
    event.participant_id = gateway->self_participant_id;
    event.client_request_id = request_id;
    event.data.draw = *operation;
    return dg_loopback_apply(gateway, &event, events);
}

static TgResult dg_loopback_guess_impl(
    void *state,
    uint64_t request_id,
    const char *guess,
    DgEventQueue *events
)
{
    DgLoopbackGateway *gateway = state;
    if (!gateway->room_initialized || guess == NULL) {
        return dg_loopback_reject(gateway, request_id, events, "no active room", 0u);
    }
    DgRoomEvent event;
    memset(&event, 0, sizeof(event));
    event.type = DG_ROOM_EVENT_GUESS_SUBMITTED;
    event.participant_id = gateway->self_participant_id;
    event.client_request_id = request_id;
    snprintf(event.data.guess, sizeof(event.data.guess), "%s", guess);
    return dg_loopback_apply(gateway, &event, events);
}

static const DgOnlineGatewayOps DG_LOOPBACK_OPS = {
    .poll = dg_loopback_poll_impl,
    .connect = dg_loopback_connect_impl,
    .create_room = dg_loopback_create_room_impl,
    .set_ready = dg_loopback_ready_impl,
    .start_room = dg_loopback_start_impl,
    .draw = dg_loopback_draw_impl,
    .guess = dg_loopback_guess_impl
};

void dg_loopback_gateway_init(DgLoopbackGateway *gateway)
{
    if (gateway != NULL) {
        memset(gateway, 0, sizeof(*gateway));
    }
}

void dg_loopback_gateway_destroy(DgLoopbackGateway *gateway)
{
    if (gateway == NULL) {
        return;
    }
    if (gateway->room_initialized) {
        dg_room_destroy(&gateway->room);
    }
    memset(gateway, 0, sizeof(*gateway));
}

DgOnlineGateway dg_loopback_gateway_port(DgLoopbackGateway *gateway)
{
    return (DgOnlineGateway){&DG_LOOPBACK_OPS, gateway};
}
