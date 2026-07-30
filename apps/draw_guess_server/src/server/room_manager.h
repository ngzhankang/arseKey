#ifndef DRAW_GUESS_SERVER_ROOM_MANAGER_H
#define DRAW_GUESS_SERVER_ROOM_MANAGER_H

#include <draw_protocol/protocol.h>
#include <draw_room/room.h>

#define DG_SERVER_ROOM_MAX 32u
#define DG_SERVER_CANVAS_CELL_MAX 12000u
#define DG_SERVER_ROOM_CODE_LENGTH 6u

typedef struct DgRoomBinding {
    uint64_t room_id;
    uint64_t participant_id;
} DgRoomBinding;

typedef struct DgManagedRoom {
    bool active;
    DgRoom room;
    bool has_deadline;
    uint32_t deadline_round;
    uint64_t round_deadline_ms;
} DgManagedRoom;

typedef struct DgRoomManager {
    DgManagedRoom rooms[DG_SERVER_ROOM_MAX];
    uint64_t next_room_id;
    uint64_t directory_revision;
    size_t active_room_count;
} DgRoomManager;

/* Invoked by dg_room_manager_tick once per room whose round deadline elapsed,
 * after the DG_ROOM_EVENT_ROUND_TIMEOUT event has already been applied. The
 * room_manager layer has no knowledge of connections/sockets, so broadcasting
 * the resulting effects is left to the caller (the server app). */
typedef void (*DgRoomEffectsCallback)(void *context, const DgRoom *room, const DgRoomEffectList *effects);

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
    uint64_t now_ms,
    DgRoomEffectList *effects
);
void dg_room_manager_tick(
    DgRoomManager *manager,
    uint64_t now_ms,
    DgRoomEffectsCallback callback,
    void *context
);
DgRoom *dg_room_manager_find(DgRoomManager *manager, uint64_t room_id);
const DgRoom *dg_room_manager_find_const(const DgRoomManager *manager, uint64_t room_id);
DgRoom *dg_room_manager_find_by_code(DgRoomManager *manager, const char *code);
size_t dg_room_manager_list_public(const DgRoomManager *manager, DgRoomListEntry *out, size_t capacity);
bool dg_room_manager_close_if_empty(DgRoomManager *manager, uint64_t room_id);

#endif
