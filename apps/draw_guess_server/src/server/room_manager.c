#include "server/room_manager.h"

#include <stdio.h>
#include <string.h>

static bool dg_room_manager_printable_text(const char *text)
{
    if (text == NULL || text[0] == '\0') {
        return false;
    }
    for (size_t i = 0u; text[i] != '\0'; ++i) {
        unsigned char character = (unsigned char)text[i];
        if (character < 0x20u || character > 0x7eu) {
            return false;
        }
    }
    return true;
}

static bool dg_room_manager_request_valid(const DgCreateRoomRequest *request)
{
    if (request == NULL || !dg_room_manager_printable_text(request->room_name) ||
        request->min_players == 0u || request->max_players < request->min_players ||
        request->max_players > DG_ROOM_PLAYER_MAX ||
        (request->mode != DG_ROOM_MODE_RELAY && request->mode != DG_ROOM_MODE_GUESS)) {
        return false;
    }
    if (request->mode == DG_ROOM_MODE_GUESS) {
        if (!dg_room_manager_printable_text(request->prompt) ||
            !dg_room_manager_printable_text(request->allowed_glyphs) ||
            request->canvas_width == 0u || request->canvas_height == 0u) {
            return false;
        }
        size_t cell_count = (size_t)request->canvas_width * request->canvas_height;
        if (cell_count > DG_SERVER_CANVAS_CELL_MAX) {
            return false;
        }
    }
    return true;
}

bool dg_room_manager_close_if_empty(DgRoomManager *manager, uint64_t room_id)
{
    if (manager == NULL) {
        return false;
    }
    for (size_t i = 0u; i < DG_SERVER_ROOM_MAX; ++i) {
        DgManagedRoom *slot = &manager->rooms[i];
        if (!slot->active || slot->room.room_id != room_id) {
            continue;
        }
        if (slot->room.participant_count > 0u) {
            return false;
        }
        dg_room_destroy(&slot->room);
        memset(slot, 0, sizeof(*slot));
        --manager->active_room_count;
        ++manager->directory_revision;
        return true;
    }
    return false;
}

void dg_room_manager_init(DgRoomManager *manager)
{
    if (manager == NULL) {
        return;
    }
    memset(manager, 0, sizeof(*manager));
    manager->next_room_id = 1u;
}

void dg_room_manager_destroy(DgRoomManager *manager)
{
    if (manager == NULL) {
        return;
    }
    for (size_t i = 0u; i < DG_SERVER_ROOM_MAX; ++i) {
        if (manager->rooms[i].active) {
            dg_room_destroy(&manager->rooms[i].room);
        }
    }
    memset(manager, 0, sizeof(*manager));
}

DgRoom *dg_room_manager_find(DgRoomManager *manager, uint64_t room_id)
{
    if (manager == NULL || room_id == 0u) {
        return NULL;
    }
    for (size_t i = 0u; i < DG_SERVER_ROOM_MAX; ++i) {
        if (manager->rooms[i].active && manager->rooms[i].room.room_id == room_id) {
            return &manager->rooms[i].room;
        }
    }
    return NULL;
}

const DgRoom *dg_room_manager_find_const(const DgRoomManager *manager, uint64_t room_id)
{
    if (manager == NULL || room_id == 0u) {
        return NULL;
    }
    for (size_t i = 0u; i < DG_SERVER_ROOM_MAX; ++i) {
        if (manager->rooms[i].active && manager->rooms[i].room.room_id == room_id) {
            return &manager->rooms[i].room;
        }
    }
    return NULL;
}

TgResult dg_room_manager_create(
    DgRoomManager *manager,
    const DgCreateRoomRequest *request,
    uint64_t account_id,
    const char *display_name,
    uint64_t client_request_id,
    DgRoomBinding *binding,
    DgRoomSnapshot *snapshot
)
{
    if (manager == NULL || binding == NULL || snapshot == NULL ||
        !dg_room_manager_printable_text(display_name) ||
        !dg_room_manager_request_valid(request)) {
        return TG_ERR_INVALID;
    }

    DgManagedRoom *slot = NULL;
    for (size_t i = 0u; i < DG_SERVER_ROOM_MAX; ++i) {
        if (!manager->rooms[i].active) {
            slot = &manager->rooms[i];
            break;
        }
    }
    if (slot == NULL) {
        return TG_ERR_NOMEM;
    }

    DgRoomConfig config;
    memset(&config, 0, sizeof(config));
    config.min_players = request->min_players;
    config.max_players = request->max_players;
    config.is_public = request->is_public;
    snprintf(config.room_name, sizeof(config.room_name), "%s", request->room_name);
    config.mode = request->mode;
    config.rule.is_monochrome = request->is_monochrome;
    config.rule.max_drawing_submit_seconds = request->max_drawing_submit_seconds;
    config.rule.max_prompt_submit_seconds = request->max_prompt_submit_seconds;
    config.canvas_width = request->canvas_width;
    config.canvas_height = request->canvas_height;
    snprintf(config.allowed_glyphs, sizeof(config.allowed_glyphs), "%s", request->allowed_glyphs);
    snprintf(config.prompt, sizeof(config.prompt), "%s", request->prompt);

    uint64_t room_id = manager->next_room_id++;
    TgResult result = dg_room_init(&slot->room, room_id, &config);
    if (result != TG_OK) {
        return result;
    }
    slot->active = true;

    DgRoomEvent join;
    memset(&join, 0, sizeof(join));
    join.type = DG_ROOM_EVENT_PLAYER_JOIN;
    join.client_request_id = client_request_id;
    join.data.join.account_id = account_id;
    snprintf(join.data.join.display_name, sizeof(join.data.join.display_name), "%s", display_name);

    DgRoomEffectList effects;
    result = dg_room_apply_event(&slot->room, &join, &effects);
    if (result != TG_OK || effects.count == 0u || effects.items[0].type != DG_ROOM_EFFECT_BROADCAST) {
        dg_room_destroy(&slot->room);
        memset(slot, 0, sizeof(*slot));
        return result != TG_OK ? result : TG_ERR;
    }

    memset(snapshot, 0, sizeof(*snapshot));
    result = dg_room_build_snapshot(&slot->room, snapshot);
    if (result != TG_OK) {
        dg_room_destroy(&slot->room);
        memset(slot, 0, sizeof(*slot));
        return result;
    }

    binding->room_id = room_id;
    binding->participant_id = effects.items[0].participant_id;
    snapshot->self_participant_id = binding->participant_id;
    ++manager->active_room_count;
    ++manager->directory_revision;
    return TG_OK;
}

TgResult dg_room_manager_submit(
    DgRoomManager *manager,
    uint64_t room_id,
    const DgRoomEvent *event,
    DgRoomEffectList *effects
)
{
    if (manager == NULL || event == NULL || effects == NULL) {
        return TG_ERR_INVALID;
    }
    DgRoom *room = dg_room_manager_find(manager, room_id);
    if (room == NULL) {
        return TG_ERR_NOT_FOUND;
    }
    TgResult result = dg_room_apply_event(room, event, effects);
    if (result == TG_OK) {
        for (size_t i = 0u; i < effects->count; ++i) {
            if (effects->items[i].type == DG_ROOM_EFFECT_BROADCAST) {
                ++manager->directory_revision;
                break;
            }
        }
    }
    return result;
}
