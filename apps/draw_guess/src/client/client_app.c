#include "client/client_app.h"

#include <stdio.h>
#include <string.h>

#define DG_COLOR_BG 0x10141cu
#define DG_COLOR_CHROME 0x222c3au
#define DG_COLOR_TEXT 0xdce7f3u
#define DG_COLOR_MUTED 0x8091a7u
#define DG_COLOR_ACCENT 0x65d1b4u
#define DG_STYLE_BOLD 1u

static void dg_client_status(DgClientApp *app, const char *message)
{
    snprintf(app->status, sizeof(app->status), "%s", message != NULL ? message : "");
}

static int dg_clamp_int(int value, int minimum, int maximum)
{
    if (value < minimum) {
        return minimum;
    }
    if (value > maximum) {
        return maximum;
    }
    return value;
}

static DgParticipantView *dg_client_find_participant(
    DgRoomSnapshot *room,
    uint64_t participant_id
)
{
    for (uint8_t i = 0u; i < room->participant_count; ++i) {
        if (room->participants[i].participant_id == participant_id) {
            return &room->participants[i];
        }
    }
    return NULL;
}

size_t dg_client_kickable_count(const DgClientApp *app)
{
    if (!app->online.has_room) {
        return 0u;
    }
    size_t count = 0u;
    for (uint8_t i = 0u; i < app->online.room.participant_count; ++i) {
        if (app->online.room.participants[i].participant_id != app->online.self_participant_id) {
            ++count;
        }
    }
    return count;
}

const DgParticipantView *dg_client_kickable_at(const DgClientApp *app, size_t index)
{
    if (!app->online.has_room) {
        return NULL;
    }
    size_t seen = 0u;
    for (uint8_t i = 0u; i < app->online.room.participant_count; ++i) {
        const DgParticipantView *participant = &app->online.room.participants[i];
        if (participant->participant_id == app->online.self_participant_id) {
            continue;
        }
        if (seen == index) {
            return participant;
        }
        ++seen;
    }
    return NULL;
}

static TgResult dg_client_switch_page(DgClientApp *app, DgPageSlotId next_slot)
{
    if (next_slot < 0 || next_slot >= DG_PAGE_SLOT_COUNT || !app->slots[next_slot].enabled) {
        return TG_ERR_INVALID;
    }
    if (next_slot == app->active_slot) {
        return TG_OK;
    }

    DgPage *current = &app->slots[app->active_slot].page;
    if (current->initialized && current->ops->deactivate != NULL) {
        current->ops->deactivate(current, app);
    }
    if (app->slots[app->active_slot].lifetime == DG_PAGE_RECREATE && current->initialized) {
        current->ops->destroy(current, app);
        current->initialized = false;
    }

    DgPage *next = &app->slots[next_slot].page;
    if (!next->initialized) {
        if (next->ops->create == NULL || !next->ops->create(next, app)) {
            return TG_ERR;
        }
        next->initialized = true;
        next->instance_id = app->next_page_instance_id++;
    }
    app->active_slot = next_slot;
    if (next->ops->activate != NULL) {
        next->ops->activate(next, app);
    }

    char status[128];
    snprintf(status, sizeof(status), "page %u: %s", (unsigned)next_slot + 1u, dg_page_slot_title(next_slot));
    dg_client_status(app, status);
    return TG_OK;
}

/* Shallow-copies `next` from `*source`, then deep-copies the top-level canvas.
 * `threads`/`priming_submission` (relay-mode gallery data) are not reachable
 * from any snapshot this build can produce yet (see draw_room's mode gate),
 * so they stay shallow-copied; deep-copy them too before Phase 3 wires up
 * relay-mode snapshots, or this becomes a double-free once the source event
 * payload is destroyed. */
static TgResult dg_client_replace_snapshot(DgClientApp *app, const DgRoomSnapshot *source)
{
    DgRoomSnapshot next = *source;
    memset(&next.canvas, 0, sizeof(next.canvas));
    if (source->canvas.cells != NULL) {
        TgResult result = dg_canvas_clone(&next.canvas, &source->canvas);
        if (result != TG_OK) {
            return result;
        }
    }

    if (app->online.has_room) {
        dg_room_snapshot_destroy(&app->online.room);
    }
    app->online.room = next;
    app->online.has_room = true;
    app->online.needs_snapshot = false;
    app->online.self_participant_id = source->self_participant_id;
    app->online.cursor_x = 0u;
    app->online.cursor_y = 0u;
    return TG_OK;
}

static TgResult dg_client_apply_delta(DgClientApp *app, const DgRoomDelta *delta)
{
    if (!app->online.has_room || delta->room_id != app->online.room.room_id) {
        app->online.needs_snapshot = true;
        return TG_ERR_NOT_FOUND;
    }

    if (delta->room_seq <= app->online.room.room_seq) {
        return TG_OK;
    }
    if (delta->room_seq != app->online.room.room_seq + 1u) {
        app->online.needs_snapshot = true;
        return TG_ERR;
    }

    if (delta->clear_canvas) {
        dg_canvas_clear(&app->online.room.canvas);
    }
    if (delta->has_draw) {
        DgDrawRejectReason reason = dg_canvas_apply_operation(
            &app->online.room.canvas,
            &delta->draw,
            NULL
        );
        if (reason != DG_DRAW_ACCEPTED) {
            app->online.needs_snapshot = true;
            return TG_ERR;
        }
    }
    if (app->online.room.canvas.revision != delta->canvas_revision) {
        app->online.needs_snapshot = true;
        return TG_ERR;
    }

    app->online.room.room_seq = delta->room_seq;
    app->online.room.phase = delta->phase;
    app->online.room.owner_participant_id = delta->owner_participant_id;
    app->online.room.drawer_participant_id = delta->drawer_participant_id;
    if (delta->has_connection_change) {
        DgParticipantView *participant = dg_client_find_participant(
            &app->online.room,
            delta->participant_id
        );
        if (participant != NULL) {
            participant->connected = delta->participant_connected;
        } else if (delta->participant_connected && !delta->participant_removed &&
                   app->online.room.participant_count < DG_ROOM_PLAYER_MAX) {
            /* a peer's client can't be told about a new join any other way:
             * there's no resync request in this protocol, so the broadcast
             * itself has to carry enough to grow the local roster. */
            DgParticipantView *new_participant =
                &app->online.room.participants[app->online.room.participant_count++];
            memset(new_participant, 0, sizeof(*new_participant));
            new_participant->participant_id = delta->participant_id;
            new_participant->connected = true;
            snprintf(
                new_participant->display_name,
                sizeof(new_participant->display_name),
                "%s",
                delta->participant_display_name
            );
        }
    }
    return TG_OK;
}

TgResult dg_client_app_reduce_event(DgClientApp *app, const DgClientEvent *event)
{
    if (app == NULL || event == NULL) {
        return TG_ERR_INVALID;
    }

    TgResult result = TG_OK;
    if (event->type == DG_EVENT_ONLINE_CONNECTED) {
        app->online.connection_phase = DG_ONLINE_CONNECTED;
        app->online.connection_generation = event->generation;
    } else if (event->type == DG_EVENT_ONLINE_DISCONNECTED) {
        app->online.connection_phase = DG_ONLINE_CONNECTION_FAILED;
        app->online.connection_generation = event->generation;
    } else if (event->domain == DG_EVENT_ONLINE &&
               event->generation != app->online.connection_generation) {
        return TG_OK;
    } else if (event->type == DG_EVENT_ROOM_SNAPSHOT) {
        result = dg_client_replace_snapshot(app, event->payload);
    } else if (event->type == DG_EVENT_ROOM_DELTA) {
        result = dg_client_apply_delta(app, event->payload);
    } else if (event->type == DG_EVENT_ROOM_LIST) {
        app->online.room_list = *(const DgRoomListPayload *)event->payload;
        app->online.has_room_list = true;
        app->online.room_list_selected = 0u;
    } else if (event->type == DG_EVENT_REQUEST_REJECTED &&
               event->error_code == DG_PROTOCOL_ERROR_NOT_FOUND && app->online.has_room) {
        /* the server tears down connection->room_id the moment it stops
         * routing this connection to a room (voluntary leave, kick, or the
         * room vanishing under us), so this is the only signal we get that
         * we're no longer a member; treat it uniformly rather than trying
         * to distinguish leave from kick from a stale room. */
        dg_room_snapshot_destroy(&app->online.room);
        memset(&app->online.room, 0, sizeof(app->online.room));
        app->online.has_room = false;
        app->online.needs_snapshot = false;
        app->online.self_participant_id = 0u;
        app->online.kick_target_index = 0u;
    } else if (event->type == DG_EVENT_REQUEST_REJECTED && event->authoritative_revision != 0u &&
               app->online.has_room &&
               event->authoritative_revision != app->online.room.canvas.revision) {
        app->online.needs_snapshot = true;
    }

    if (event->message[0] != '\0') {
        dg_client_status(app, event->message);
    }

    for (size_t i = 0u; i < DG_PAGE_SLOT_COUNT; ++i) {
        DgPage *page = &app->slots[i].page;
        if (page->initialized && page->ops->handle_event != NULL) {
            page->ops->handle_event(page, app, event);
        }
    }
    return result;
}

static TgResult dg_client_dispatch_online(DgClientApp *app, const DgClientCommand *command)
{
    switch (command->type) {
    case DG_COMMAND_ONLINE_CONNECT:
        app->online.connection_phase = DG_ONLINE_CONNECTING;
        return dg_gateway_connect(app->gateway, command->request_id, &app->events);
    case DG_COMMAND_ONLINE_CREATE_ROOM:
        return dg_gateway_create_room(app->gateway, command->request_id, &app->events);
    case DG_COMMAND_ONLINE_LIST_ROOMS:
        return dg_gateway_list_rooms(app->gateway, command->request_id, &app->events);
    case DG_COMMAND_ONLINE_JOIN_ROOM: {
        if (!app->online.has_room_list ||
            app->online.room_list_selected >= app->online.room_list.entry_count) {
            return TG_ERR_NOT_FOUND;
        }
        const char *code = app->online.room_list.entries[app->online.room_list_selected].code;
        return dg_gateway_join_room(app->gateway, command->request_id, code, &app->events);
    }
    case DG_COMMAND_ONLINE_START:
        return dg_gateway_start_room(app->gateway, command->request_id, &app->events);
    case DG_COMMAND_ONLINE_CONFIGURE_ROOM: {
        if (!app->online.has_room) {
            return TG_ERR_NOT_FOUND;
        }
        /* the client only ever creates guess-mode rooms with these fixed
         * canvas/prompt settings (see tcp_create_room_impl), and the wire
         * snapshot doesn't carry them back, so reconfiguring reuses those
         * same known-good values rather than round-tripping opaque state. */
        DgConfigureRoomRequest request;
        memset(&request, 0, sizeof(request));
        snprintf(request.room_name, sizeof(request.room_name), "%s", app->online.room.room_name);
        request.min_players = 1u;
        request.max_players = app->online.config_max_players;
        request.is_public = app->online.config_is_public;
        request.canvas_width = 48u;
        request.canvas_height = 16u;
        snprintf(request.allowed_glyphs, sizeof(request.allowed_glyphs), " <>/\\|_-.oO#*@+");
        snprintf(request.prompt, sizeof(request.prompt), "cat");
        return dg_gateway_configure_room(app->gateway, command->request_id, &request, &app->events);
    }
    case DG_COMMAND_ONLINE_KICK_PLAYER: {
        if (!app->online.has_room || command->data.target_participant_id == 0u) {
            return TG_ERR_NOT_FOUND;
        }
        return dg_gateway_kick_player(
            app->gateway,
            command->request_id,
            command->data.target_participant_id,
            &app->events
        );
    }
    case DG_COMMAND_ONLINE_LEAVE_ROOM:
        if (!app->online.has_room) {
            return TG_ERR_NOT_FOUND;
        }
        return dg_gateway_leave_room(app->gateway, command->request_id, &app->events);
    case DG_COMMAND_ONLINE_END_GAME:
        if (!app->online.has_room) {
            return TG_ERR_NOT_FOUND;
        }
        return dg_gateway_end_game(app->gateway, command->request_id, &app->events);
    case DG_COMMAND_ONLINE_MOVE_CURSOR:
        if (!app->online.has_room) {
            return TG_ERR_NOT_FOUND;
        }
        app->online.cursor_x = (uint16_t)dg_clamp_int(
            app->online.cursor_x + command->data.movement.dx,
            0,
            app->online.room.canvas.width - 1
        );
        app->online.cursor_y = (uint16_t)dg_clamp_int(
            app->online.cursor_y + command->data.movement.dy,
            0,
            app->online.room.canvas.height - 1
        );
        return TG_OK;
    case DG_COMMAND_ONLINE_DRAW: {
        if (!app->online.has_room) {
            return TG_ERR_NOT_FOUND;
        }
        DgDrawOperation operation;
        memset(&operation, 0, sizeof(operation));
        operation.client_operation_id = app->online.next_operation_id++;
        operation.expected_canvas_revision = app->online.room.canvas.revision;
        operation.patch_count = 1u;
        operation.patches[0].x = app->online.cursor_x;
        operation.patches[0].y = app->online.cursor_y;
        operation.patches[0].cell.glyph = app->online.brushes[app->online.brush_index];
        operation.patches[0].cell.color = (uint8_t)(app->online.brush_index % 8u);
        return dg_gateway_draw(
            app->gateway,
            command->request_id,
            &operation,
            &app->events
        );
    }
    case DG_COMMAND_ONLINE_NEXT_BRUSH:
        app->online.brush_index = (uint8_t)((app->online.brush_index + 1u) %
            strlen(app->online.brushes));
        return TG_OK;
    case DG_COMMAND_ONLINE_GUESS:
        return dg_gateway_guess(
            app->gateway,
            command->request_id,
            command->data.guess,
            &app->events
        );
    default:
        return TG_ERR_UNSUPPORTED;
    }
}

static TgResult dg_client_dispatch(DgClientApp *app, const DgClientCommand *command)
{
    switch (command->type) {
    case DG_COMMAND_SWITCH_PAGE:
        return dg_client_switch_page(app, (DgPageSlotId)command->data.page_slot);
    case DG_COMMAND_QUIT:
        app->running = false;
        return TG_OK;
    case DG_COMMAND_LOCAL_MOVE_CURSOR:
        app->offline.cursor_x = (uint16_t)dg_clamp_int(
            app->offline.cursor_x + command->data.movement.dx,
            0,
            app->offline.canvas.width - 1
        );
        app->offline.cursor_y = (uint16_t)dg_clamp_int(
            app->offline.cursor_y + command->data.movement.dy,
            0,
            app->offline.canvas.height - 1
        );
        return TG_OK;
    case DG_COMMAND_LOCAL_DRAW:
        return dg_canvas_set(
            &app->offline.canvas,
            app->offline.cursor_x,
            app->offline.cursor_y,
            (DgCanvasCell){
                app->offline.brushes[app->offline.brush_index],
                (uint8_t)(app->offline.brush_index % 8u)
            }
        );
    case DG_COMMAND_LOCAL_CLEAR:
        dg_canvas_clear(&app->offline.canvas);
        dg_client_status(app, "local canvas cleared");
        return TG_OK;
    case DG_COMMAND_LOCAL_NEXT_BRUSH:
        app->offline.brush_index = (uint8_t)((app->offline.brush_index + 1u) %
            strlen(app->offline.brushes));
        return TG_OK;
    default:
        return dg_client_dispatch_online(app, command);
    }
}

bool dg_client_app_submit(DgClientApp *app, DgClientCommand command)
{
    if (app == NULL) {
        return false;
    }
    if (command.request_id == 0u) {
        command.request_id = app->next_request_id++;
    }
    return dg_command_queue_push(&app->commands, &command);
}

TgResult dg_client_app_pump(DgClientApp *app)
{
    if (app == NULL) {
        return TG_ERR_INVALID;
    }

    TgResult first_error = TG_OK;
    DgClientCommand command;
    while (dg_command_queue_pop(&app->commands, &command)) {
        TgResult result = dg_client_dispatch(app, &command);
        if (result != TG_OK && first_error == TG_OK) {
            first_error = result;
        }
    }

    DgClientEvent event;
    while (dg_event_queue_pop(&app->events, &event)) {
        TgResult result = dg_client_app_reduce_event(app, &event);
        if (result != TG_OK && first_error == TG_OK) {
            first_error = result;
        }
        dg_event_destroy(&event);
    }
    return first_error;
}

static void dg_client_render_chrome(DgClientApp *app)
{
    DgSurface *surface = &app->graphics.chrome_surface;
    dg_surface_clear_transparent(surface);

    for (uint16_t x = 0u; x < surface->width; ++x) {
        dg_surface_put_cell(surface, x, 0, ' ', DG_COLOR_TEXT, DG_COLOR_CHROME, 0u);
        dg_surface_put_cell(
            surface,
            x,
            surface->height - 1,
            ' ',
            DG_COLOR_TEXT,
            DG_COLOR_CHROME,
            0u
        );
    }
    dg_surface_put_text(
        surface,
        1,
        0,
        "1 Help  2 Docs  3 Canvas  4 Rules  5 Profile  6 PTY  7 Lobby  8 Room  9 Setup",
        DG_COLOR_TEXT,
        DG_COLOR_CHROME,
        0u
    );

    char active[64];
    snprintf(active, sizeof(active), "[%u %s]", (unsigned)app->active_slot + 1u,
             dg_page_slot_title(app->active_slot));
    int active_x = surface->width - (int)strlen(active) - 1;
    if (active_x > 0) {
        dg_surface_put_text(
            surface,
            active_x,
            1,
            active,
            DG_COLOR_ACCENT,
            DG_COLOR_BG,
            DG_STYLE_BOLD
        );
    }
    dg_surface_put_text(
        surface,
        1,
        surface->height - 1,
        app->status,
        DG_COLOR_MUTED,
        DG_COLOR_CHROME,
        0u
    );
}

static void dg_client_render(DgClientApp *app)
{
    DgPage *page = &app->slots[app->active_slot].page;
    page->ops->render(page, app, &app->graphics.page_surface);
    dg_client_render_chrome(app);

    dg_surface_clear(&app->graphics.final_surface, DG_COLOR_TEXT, DG_COLOR_BG);
    dg_surface_blit(&app->graphics.final_surface, &app->graphics.page_surface, 0, 0);
    dg_surface_blit(&app->graphics.final_surface, &app->graphics.chrome_surface, 0, 0);
}

TgResult dg_client_app_frame(DgClientApp *app, const DgInputFrame *input)
{
    if (app == NULL || input == NULL) {
        return TG_ERR_INVALID;
    }

    TgResult result = dg_gateway_poll(app->gateway, &app->events);
    TgResult poll_result = dg_client_app_pump(app);
    if (result == TG_OK) {
        result = poll_result;
    }

    if (input->quit) {
        DgClientCommand command = {.domain = DG_COMMAND_SHELL, .type = DG_COMMAND_QUIT};
        dg_client_app_submit(app, command);
    }
    if (input->requested_page >= 0 && input->requested_page < DG_PAGE_SLOT_COUNT) {
        DgClientCommand command;
        memset(&command, 0, sizeof(command));
        command.domain = DG_COMMAND_SHELL;
        command.type = DG_COMMAND_SWITCH_PAGE;
        command.data.page_slot = (uint8_t)input->requested_page;
        dg_client_app_submit(app, command);
    }

    TgResult command_result = dg_client_app_pump(app);
    if (result == TG_OK) {
        result = command_result;
    }
    if (!app->running) {
        return result;
    }

    DgPage *page = &app->slots[app->active_slot].page;
    page->ops->update(page, app, input);
    TgResult update_result = dg_client_app_pump(app);
    if (result == TG_OK) {
        result = update_result;
    }
    dg_client_render(app);
    return result;
}

TgResult dg_client_app_init(
    DgClientApp *app,
    uint16_t width,
    uint16_t height,
    DgOnlineGateway gateway
)
{
    if (app == NULL || width < 72u || height < 24u || gateway.ops == NULL || gateway.state == NULL) {
        return TG_ERR_INVALID;
    }
    memset(app, 0, sizeof(*app));
    app->running = true;
    app->active_slot = DG_PAGE_HELP;
    app->next_page_instance_id = 1u;
    app->next_request_id = 1u;
    app->online.next_operation_id = 1u;
    app->online.config_is_public = true;
    app->online.config_max_players = 8u;
    snprintf(app->offline.brushes, sizeof(app->offline.brushes), "#@*o+./\\");
    snprintf(app->online.brushes, sizeof(app->online.brushes), "#@*o+./\\");

    TgResult result = dg_canvas_init(&app->offline.canvas, 48u, 16u);
    if (result != TG_OK) {
        dg_client_app_destroy(app);
        return result;
    }
    result = dg_surface_init(&app->graphics.page_surface, width, height);
    if (result == TG_OK) {
        result = dg_surface_init(&app->graphics.chrome_surface, width, height);
    }
    if (result == TG_OK) {
        result = dg_surface_init(&app->graphics.final_surface, width, height);
    }
    if (result != TG_OK) {
        dg_client_app_destroy(app);
        return result;
    }

    app->gateway = gateway;

    const DgPageOps *ops = dg_builtin_page_ops();
    for (size_t i = 0u; i < DG_PAGE_SLOT_COUNT; ++i) {
        app->slots[i].enabled = true;
        app->slots[i].lifetime = i == DG_PAGE_HELP
            ? DG_PAGE_ALWAYS
            : DG_PAGE_LAZY_PERSISTENT;
        app->slots[i].page.ops = ops;
        app->slots[i].page.slot_id = (DgPageSlotId)i;
    }

    DgPage *help = &app->slots[DG_PAGE_HELP].page;
    if (!help->ops->create(help, app)) {
        dg_client_app_destroy(app);
        return TG_ERR;
    }
    help->initialized = true;
    help->instance_id = app->next_page_instance_id++;
    help->ops->activate(help, app);
    dg_client_status(app, "offline-ready | online gateway idle | Q/Esc quits");
    dg_client_render(app);
    return TG_OK;
}

void dg_client_app_destroy(DgClientApp *app)
{
    if (app == NULL) {
        return;
    }
    for (size_t i = 0u; i < DG_PAGE_SLOT_COUNT; ++i) {
        DgPage *page = &app->slots[i].page;
        if (page->initialized && page->ops != NULL && page->ops->destroy != NULL) {
            page->ops->destroy(page, app);
        }
    }
    dg_event_queue_clear(&app->events);
    if (app->online.has_room) {
        dg_room_snapshot_destroy(&app->online.room);
    }
    dg_canvas_destroy(&app->offline.canvas);
    dg_surface_destroy(&app->graphics.page_surface);
    dg_surface_destroy(&app->graphics.chrome_surface);
    dg_surface_destroy(&app->graphics.final_surface);
    memset(app, 0, sizeof(*app));
}

const DgSurface *dg_client_app_surface(const DgClientApp *app)
{
    return app != NULL ? &app->graphics.final_surface : NULL;
}
