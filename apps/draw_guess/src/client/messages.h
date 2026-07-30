#ifndef DRAW_GUESS_CLIENT_MESSAGES_H
#define DRAW_GUESS_CLIENT_MESSAGES_H

#include <draw_protocol/model.h>
#include <draw_protocol/protocol.h>

#define DG_CLIENT_QUEUE_CAPACITY 32u
#define DG_CLIENT_ROOM_LIST_MAX 16u

typedef enum DgCommandDomain {
    DG_COMMAND_SHELL = 0,
    DG_COMMAND_OFFLINE,
    DG_COMMAND_ONLINE
} DgCommandDomain;

typedef enum DgCommandType {
    DG_COMMAND_SWITCH_PAGE = 0,
    DG_COMMAND_QUIT,
    DG_COMMAND_LOCAL_MOVE_CURSOR,
    DG_COMMAND_LOCAL_DRAW,
    DG_COMMAND_LOCAL_CLEAR,
    DG_COMMAND_LOCAL_NEXT_BRUSH,
    DG_COMMAND_ONLINE_CONNECT,
    DG_COMMAND_ONLINE_CREATE_ROOM,
    DG_COMMAND_ONLINE_LIST_ROOMS,
    DG_COMMAND_ONLINE_JOIN_ROOM,
    DG_COMMAND_ONLINE_START,
    DG_COMMAND_ONLINE_MOVE_CURSOR,
    DG_COMMAND_ONLINE_DRAW,
    DG_COMMAND_ONLINE_NEXT_BRUSH,
    DG_COMMAND_ONLINE_GUESS,
    DG_COMMAND_ONLINE_CONFIGURE_ROOM,
    DG_COMMAND_ONLINE_KICK_PLAYER,
    DG_COMMAND_ONLINE_LEAVE_ROOM,
    DG_COMMAND_ONLINE_END_GAME
} DgCommandType;

typedef struct DgClientCommand {
    DgCommandDomain domain;
    DgCommandType type;
    uint64_t request_id;
    union {
        uint8_t page_slot;
        struct {
            int dx;
            int dy;
        } movement;
        char guess[64];
        char room_code[8];
        uint64_t target_participant_id;
    } data;
} DgClientCommand;

typedef enum DgEventDomain {
    DG_EVENT_SHELL = 0,
    DG_EVENT_OFFLINE,
    DG_EVENT_ONLINE
} DgEventDomain;

typedef enum DgEventType {
    DG_EVENT_STATUS = 0,
    DG_EVENT_ONLINE_CONNECTED,
    DG_EVENT_ONLINE_DISCONNECTED,
    DG_EVENT_ROOM_SNAPSHOT,
    DG_EVENT_ROOM_DELTA,
    DG_EVENT_ROOM_LIST,
    DG_EVENT_REQUEST_REJECTED
} DgEventType;

typedef struct DgRoomListPayload {
    DgRoomListEntry entries[DG_CLIENT_ROOM_LIST_MAX];
    size_t entry_count;
} DgRoomListPayload;

typedef void (*DgPayloadDestroyFn)(void *payload);

typedef struct DgClientEvent {
    DgEventDomain domain;
    DgEventType type;
    uint64_t request_id;
    uint64_t generation;
    uint64_t authoritative_revision;
    DgProtocolErrorCode error_code;
    void *payload;
    DgPayloadDestroyFn destroy_payload;
    char message[96];
} DgClientEvent;

typedef struct DgCommandQueue {
    DgClientCommand items[DG_CLIENT_QUEUE_CAPACITY];
    size_t head;
    size_t count;
} DgCommandQueue;

typedef struct DgEventQueue {
    DgClientEvent items[DG_CLIENT_QUEUE_CAPACITY];
    size_t head;
    size_t count;
} DgEventQueue;

bool dg_command_queue_push(DgCommandQueue *queue, const DgClientCommand *command);
bool dg_command_queue_pop(DgCommandQueue *queue, DgClientCommand *command);

bool dg_event_queue_push(DgEventQueue *queue, const DgClientEvent *event);
bool dg_event_queue_pop(DgEventQueue *queue, DgClientEvent *event);
void dg_event_destroy(DgClientEvent *event);
void dg_event_queue_clear(DgEventQueue *queue);
void dg_room_snapshot_payload_destroy(void *payload);

#endif
