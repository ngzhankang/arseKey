#ifndef DRAW_GUESS_SERVER_ROOM_MANAGER_H
#define DRAW_GUESS_SERVER_ROOM_MANAGER_H

#include <draw_protocol/protocol.h>
#include <draw_room/room.h>

#define DG_SERVER_ROOM_MAX 32u
#define DG_SERVER_CANVAS_CELL_MAX 12000u

typedef struct DgRoomBinding {
    uint64_t room_id;
    uint64_t participant_id;
} DgRoomBinding;

typedef struct DgManagedRoom {
    bool active;
    DgRoom room;
} DgManagedRoom;

typedef struct DgRoomManager {
    DgManagedRoom rooms[DG_SERVER_ROOM_MAX];
    uint64_t next_room_id;
    uint64_t directory_revision;
    size_t active_room_count;
} DgRoomManager;

void dg_room_manager_init(DgRoomManager *manager);
void dg_room_manager_destroy(DgRoomManager *manager);

TgResult dg_room_manager_create(
    DgRoomManager *manager,
    const DgCreateRoomRequest *request,
    uint64_t account_id,
    const char *display_name,
    uint64_t client_request_id,
    DgRoomBinding *binding,
    DgRoomSnapshot *snapshot
);
TgResult dg_room_manager_submit(
    DgRoomManager *manager,
    uint64_t room_id,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
);
DgRoom *dg_room_manager_find(DgRoomManager *manager, uint64_t room_id);
const DgRoom *dg_room_manager_find_const(const DgRoomManager *manager, uint64_t room_id);
bool dg_room_manager_close_if_empty(DgRoomManager *manager, uint64_t room_id);

#endif
