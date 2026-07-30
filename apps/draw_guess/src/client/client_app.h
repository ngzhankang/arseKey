#ifndef DRAW_GUESS_CLIENT_APP_H
#define DRAW_GUESS_CLIENT_APP_H

#include "client/gateway.h"
#include "client/page.h"

typedef enum DgOnlineConnectionPhase {
    DG_ONLINE_DISCONNECTED = 0,
    DG_ONLINE_CONNECTING,
    DG_ONLINE_CONNECTED,
    DG_ONLINE_CONNECTION_FAILED
} DgOnlineConnectionPhase;

typedef struct DgOfflineContext {
    DgCanvas canvas;
    uint16_t cursor_x;
    uint16_t cursor_y;
    uint8_t brush_index;
    char brushes[16];
} DgOfflineContext;

typedef struct DgOnlineContext {
    DgOnlineConnectionPhase connection_phase;
    uint64_t connection_generation;
    bool has_room;
    bool needs_snapshot;
    uint64_t self_participant_id;
    DgRoomSnapshot room;
    uint16_t cursor_x;
    uint16_t cursor_y;
    uint8_t brush_index;
    char brushes[16];
    uint64_t next_operation_id;
    bool has_room_list;
    DgRoomListPayload room_list;
    size_t room_list_selected;
    bool config_is_public;
    uint32_t config_max_players;
    size_t kick_target_index;
} DgOnlineContext;

typedef struct DgGraphicsContext {
    DgSurface page_surface;
    DgSurface chrome_surface;
    DgSurface final_surface;
} DgGraphicsContext;

struct DgClientApp {
    bool running;
    DgPageSlot slots[DG_PAGE_SLOT_COUNT];
    DgPageSlotId active_slot;
    uint64_t next_page_instance_id;
    uint64_t next_request_id;

    DgOfflineContext offline;
    DgOnlineContext online;
    DgCommandQueue commands;
    DgEventQueue events;

    DgOnlineGateway gateway;
    DgGraphicsContext graphics;

    char status[128];
};

TgResult dg_client_app_init(
    DgClientApp *app,
    uint16_t width,
    uint16_t height,
    DgOnlineGateway gateway
);
void dg_client_app_destroy(DgClientApp *app);

bool dg_client_app_submit(DgClientApp *app, DgClientCommand command);
TgResult dg_client_app_pump(DgClientApp *app);
TgResult dg_client_app_frame(DgClientApp *app, const DgInputFrame *input);
TgResult dg_client_app_reduce_event(DgClientApp *app, const DgClientEvent *event);

const DgSurface *dg_client_app_surface(const DgClientApp *app);

int dg_clamp_int(int value, int minimum, int maximum);
size_t dg_client_kickable_count(const DgClientApp *app);
const DgParticipantView *dg_client_kickable_at(const DgClientApp *app, size_t index);

#endif
