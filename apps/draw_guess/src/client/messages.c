#include "client/messages.h"

#include <stdlib.h>
#include <string.h>

bool dg_command_queue_push(DgCommandQueue *queue, const DgClientCommand *command)
{
    if (queue == NULL || command == NULL || queue->count >= DG_CLIENT_QUEUE_CAPACITY) {
        return false;
    }
    size_t tail = (queue->head + queue->count) % DG_CLIENT_QUEUE_CAPACITY;
    queue->items[tail] = *command;
    ++queue->count;
    return true;
}

bool dg_command_queue_pop(DgCommandQueue *queue, DgClientCommand *command)
{
    if (queue == NULL || command == NULL || queue->count == 0u) {
        return false;
    }
    *command = queue->items[queue->head];
    queue->head = (queue->head + 1u) % DG_CLIENT_QUEUE_CAPACITY;
    --queue->count;
    return true;
}

bool dg_event_queue_push(DgEventQueue *queue, const DgClientEvent *event)
{
    if (queue == NULL || event == NULL || queue->count >= DG_CLIENT_QUEUE_CAPACITY) {
        return false;
    }
    size_t tail = (queue->head + queue->count) % DG_CLIENT_QUEUE_CAPACITY;
    queue->items[tail] = *event;
    ++queue->count;
    return true;
}

bool dg_event_queue_pop(DgEventQueue *queue, DgClientEvent *event)
{
    if (queue == NULL || event == NULL || queue->count == 0u) {
        return false;
    }
    *event = queue->items[queue->head];
    memset(&queue->items[queue->head], 0, sizeof(queue->items[queue->head]));
    queue->head = (queue->head + 1u) % DG_CLIENT_QUEUE_CAPACITY;
    --queue->count;
    return true;
}

void dg_event_destroy(DgClientEvent *event)
{
    if (event == NULL) {
        return;
    }
    if (event->destroy_payload != NULL) {
        event->destroy_payload(event->payload);
    }
    memset(event, 0, sizeof(*event));
}

void dg_event_queue_clear(DgEventQueue *queue)
{
    if (queue == NULL) {
        return;
    }
    DgClientEvent event;
    while (dg_event_queue_pop(queue, &event)) {
        dg_event_destroy(&event);
    }
    memset(queue, 0, sizeof(*queue));
}

void dg_room_snapshot_payload_destroy(void *payload)
{
    DgRoomSnapshot *snapshot = payload;
    if (snapshot == NULL) {
        return;
    }
    dg_room_snapshot_destroy(snapshot);
    free(snapshot);
}
