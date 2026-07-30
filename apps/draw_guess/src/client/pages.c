#include "client/client_app.h"

#include <stdio.h>
#include <string.h>

#define DG_COLOR_BG 0x10141cu
#define DG_COLOR_PANEL 0x18202bu
#define DG_COLOR_TEXT 0xdce7f3u
#define DG_COLOR_MUTED 0x8091a7u
#define DG_COLOR_ACCENT 0x65d1b4u
#define DG_COLOR_WARN 0xffca70u
#define DG_COLOR_CURSOR 0xff6b9au
#define DG_STYLE_BOLD 1u
#define DG_STYLE_REVERSE (1u << 4)

static const char *const DG_PAGE_TITLES[DG_PAGE_SLOT_COUNT] = {
    "Help",
    "Documents",
    "Local Canvas",
    "Rules & Prompts",
    "Local Profile",
    "PTY",
    "Online Lobby",
    "Online Room",
    "Settings"
};

const char *dg_page_slot_title(DgPageSlotId slot)
{
    if (slot < 0 || slot >= DG_PAGE_SLOT_COUNT) {
        return "Unknown";
    }
    return DG_PAGE_TITLES[slot];
}

static bool dg_page_create(DgPage *page, DgClientApp *app)
{
    (void)app;
    page->dirty = true;
    return true;
}

static void dg_page_destroy(DgPage *page, DgClientApp *app)
{
    (void)app;
    page->state = NULL;
}

static void dg_page_activate(DgPage *page, DgClientApp *app)
{
    (void)app;
    page->active = true;
    page->dirty = true;
}

static void dg_page_deactivate(DgPage *page, DgClientApp *app)
{
    (void)app;
    page->active = false;
}

static void dg_page_handle_event(DgPage *page, DgClientApp *app, const DgClientEvent *event)
{
    (void)app;
    (void)event;
    page->dirty = true;
}

static int dg_page_clamp_int(int value, int minimum, int maximum)
{
    if (value < minimum) {
        return minimum;
    }
    if (value > maximum) {
        return maximum;
    }
    return value;
}

static void dg_submit_simple(DgClientApp *app, DgCommandDomain domain, DgCommandType type)
{
    DgClientCommand command;
    memset(&command, 0, sizeof(command));
    command.domain = domain;
    command.type = type;
    dg_client_app_submit(app, command);
}

static void dg_submit_movement(
    DgClientApp *app,
    DgCommandType type,
    int dx,
    int dy
)
{
    DgClientCommand command;
    memset(&command, 0, sizeof(command));
    command.domain = type == DG_COMMAND_LOCAL_MOVE_CURSOR ? DG_COMMAND_OFFLINE : DG_COMMAND_ONLINE;
    command.type = type;
    command.data.movement.dx = dx;
    command.data.movement.dy = dy;
    dg_client_app_submit(app, command);
}

static void dg_page_update(DgPage *page, DgClientApp *app, const DgInputFrame *input)
{
    if (page->slot_id == DG_PAGE_LOCAL_CANVAS) {
        if (input->move_x != 0 || input->move_y != 0) {
            dg_submit_movement(
                app,
                DG_COMMAND_LOCAL_MOVE_CURSOR,
                input->move_x,
                input->move_y
            );
        }
        if (input->draw) {
            dg_submit_simple(app, DG_COMMAND_OFFLINE, DG_COMMAND_LOCAL_DRAW);
        }
        if (input->clear) {
            dg_submit_simple(app, DG_COMMAND_OFFLINE, DG_COMMAND_LOCAL_CLEAR);
        }
        if (input->next_brush) {
            dg_submit_simple(app, DG_COMMAND_OFFLINE, DG_COMMAND_LOCAL_NEXT_BRUSH);
        }
    } else if (page->slot_id == DG_PAGE_LOBBY) {
        if (input->connect) {
            dg_submit_simple(app, DG_COMMAND_ONLINE, DG_COMMAND_ONLINE_CONNECT);
        }
        if (input->create_room) {
            dg_submit_simple(app, DG_COMMAND_ONLINE, DG_COMMAND_ONLINE_CREATE_ROOM);
        }
        if (input->list_rooms) {
            dg_submit_simple(app, DG_COMMAND_ONLINE, DG_COMMAND_ONLINE_LIST_ROOMS);
        }
        if (app->online.has_room_list && app->online.room_list.entry_count > 0u && input->move_y != 0) {
            size_t count = app->online.room_list.entry_count;
            size_t selected = app->online.room_list_selected;
            app->online.room_list_selected = (size_t)(((int)selected + input->move_y + (int)count) % (int)count);
        }
        if (input->join_room) {
            dg_submit_simple(app, DG_COMMAND_ONLINE, DG_COMMAND_ONLINE_JOIN_ROOM);
        }
    } else if (page->slot_id == DG_PAGE_ROOM) {
        if (input->move_x != 0 || input->move_y != 0) {
            dg_submit_movement(
                app,
                DG_COMMAND_ONLINE_MOVE_CURSOR,
                input->move_x,
                input->move_y
            );
        }
        if (input->draw) {
            dg_submit_simple(app, DG_COMMAND_ONLINE, DG_COMMAND_ONLINE_DRAW);
        }
        if (input->next_brush) {
            dg_submit_simple(app, DG_COMMAND_ONLINE, DG_COMMAND_ONLINE_NEXT_BRUSH);
        }
        if (input->start) {
            dg_submit_simple(app, DG_COMMAND_ONLINE, DG_COMMAND_ONLINE_START);
        }
        if (input->guess) {
            DgClientCommand command;
            memset(&command, 0, sizeof(command));
            command.domain = DG_COMMAND_ONLINE;
            command.type = DG_COMMAND_ONLINE_GUESS;
            snprintf(command.data.guess, sizeof(command.data.guess), "cat");
            dg_client_app_submit(app, command);
        }
        if (input->toggle_visibility) {
            app->online.config_is_public = !app->online.config_is_public;
        }
        if (input->max_players_delta != 0) {
            uint32_t minimum = app->online.has_room
                ? app->online.room.participant_count
                : 1u;
            if (minimum < 1u) {
                minimum = 1u;
            }
            int next = (int)app->online.config_max_players + input->max_players_delta;
            app->online.config_max_players = (uint32_t)dg_page_clamp_int(next, (int)minimum, DG_ROOM_PLAYER_MAX);
        }
        if (input->configure_submit) {
            dg_submit_simple(app, DG_COMMAND_ONLINE, DG_COMMAND_ONLINE_CONFIGURE_ROOM);
        }
        if (input->kick_cycle != 0) {
            size_t count = dg_client_kickable_count(app);
            if (count > 0u) {
                size_t selected = app->online.kick_target_index;
                app->online.kick_target_index =
                    (size_t)(((int)selected + input->kick_cycle + (int)count) % (int)count);
            }
        }
        if (input->kick) {
            const DgParticipantView *target = dg_client_kickable_at(app, app->online.kick_target_index);
            if (target != NULL) {
                DgClientCommand command;
                memset(&command, 0, sizeof(command));
                command.domain = DG_COMMAND_ONLINE;
                command.type = DG_COMMAND_ONLINE_KICK_PLAYER;
                command.data.target_participant_id = target->participant_id;
                dg_client_app_submit(app, command);
            }
        }
        if (input->leave_room) {
            dg_submit_simple(app, DG_COMMAND_ONLINE, DG_COMMAND_ONLINE_LEAVE_ROOM);
        }
        if (input->end_game) {
            dg_submit_simple(app, DG_COMMAND_ONLINE, DG_COMMAND_ONLINE_END_GAME);
        }
    }
}

static void dg_render_heading(DgSurface *target, const char *title, const char *subtitle)
{
    dg_surface_put_text(target, 3, 3, title, DG_COLOR_ACCENT, DG_COLOR_BG, DG_STYLE_BOLD);
    dg_surface_put_text(target, 3, 4, subtitle, DG_COLOR_MUTED, DG_COLOR_BG, 0u);
}

static void dg_render_help(DgSurface *target)
{
    dg_render_heading(target, "ASCII Draw & Guess", "Architecture-first playable vertical slice");
    dg_surface_box(target, (TgRecti){3, 7, 62, 16}, DG_COLOR_MUTED, DG_COLOR_PANEL);
    dg_surface_put_text(target, 5, 9, "1-9        switch persistent page slots", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
    dg_surface_put_text(target, 5, 11, "Arrows/WASD move the active canvas cursor", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
    dg_surface_put_text(target, 5, 13, "Space/Enter draw    P next brush    C clear local", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
    dg_surface_put_text(target, 5, 15, "Lobby: C connect, N create, L list, W/S select, J join", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
    dg_surface_put_text(target, 5, 17, "Room: T start, G demo guess, X leave", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
    dg_surface_put_text(target, 5, 19, "Room owner: V/=/- configure, F apply, ,/. K kick, E end game", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
    dg_surface_put_text(target, 5, 21, "Q/Esc       quit", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
}

static uint32_t dg_canvas_color(uint8_t color)
{
    static const uint32_t palette[] = {
        0xf16d7au, 0xffca70u, 0x65d1b4u, 0x65aef7u,
        0xba8df4u, 0xff8fcbu, 0xc8d4e3u, 0xffffffu
    };
    return palette[color % (sizeof(palette) / sizeof(palette[0]))];
}

static void dg_render_canvas(
    DgSurface *target,
    const DgCanvas *canvas,
    uint16_t cursor_x,
    uint16_t cursor_y,
    int origin_x,
    int origin_y
)
{
    int visible_width = canvas->width;
    int visible_height = canvas->height;
    if (origin_x + visible_width + 2 >= target->width) {
        visible_width = target->width - origin_x - 3;
    }
    if (origin_y + visible_height + 2 >= target->height) {
        visible_height = target->height - origin_y - 3;
    }
    if (visible_width <= 0 || visible_height <= 0) {
        return;
    }

    dg_surface_box(
        target,
        (TgRecti){origin_x, origin_y, visible_width + 2, visible_height + 2},
        DG_COLOR_MUTED,
        DG_COLOR_PANEL
    );
    for (int y = 0; y < visible_height; ++y) {
        for (int x = 0; x < visible_width; ++x) {
            const DgCanvasCell *cell = dg_canvas_cell(canvas, (uint16_t)x, (uint16_t)y);
            uint16_t style = (x == cursor_x && y == cursor_y) ? DG_STYLE_REVERSE : 0u;
            uint32_t foreground = (x == cursor_x && y == cursor_y)
                ? DG_COLOR_CURSOR
                : dg_canvas_color(cell->color);
            dg_surface_put_cell(
                target,
                origin_x + x + 1,
                origin_y + y + 1,
                cell->glyph,
                foreground,
                DG_COLOR_PANEL,
                style
            );
        }
    }
}

static void dg_render_local_canvas(const DgClientApp *app, DgSurface *target)
{
    char subtitle[128];
    snprintf(
        subtitle,
        sizeof(subtitle),
        "Offline document | revision %llu | brush '%c'",
        (unsigned long long)app->offline.canvas.revision,
        app->offline.brushes[app->offline.brush_index]
    );
    dg_render_heading(target, "Local Canvas", subtitle);
    dg_render_canvas(
        target,
        &app->offline.canvas,
        app->offline.cursor_x,
        app->offline.cursor_y,
        3,
        7
    );
}

static const char *dg_connection_string(DgOnlineConnectionPhase phase)
{
    switch (phase) {
    case DG_ONLINE_DISCONNECTED:
        return "disconnected";
    case DG_ONLINE_CONNECTING:
        return "connecting";
    case DG_ONLINE_CONNECTED:
        return "connected";
    case DG_ONLINE_CONNECTION_FAILED:
        return "failed";
    default:
        return "unknown";
    }
}

static void dg_render_lobby(const DgClientApp *app, DgSurface *target)
{
    char subtitle[128];
    snprintf(
        subtitle,
        sizeof(subtitle),
        "Gateway: %s | generation %llu",
        dg_connection_string(app->online.connection_phase),
        (unsigned long long)app->online.connection_generation
    );
    dg_render_heading(target, "Online Lobby", subtitle);
    dg_surface_box(target, (TgRecti){3, 7, 64, 12}, DG_COLOR_MUTED, DG_COLOR_PANEL);
    dg_surface_put_text(target, 5, 9, "C  connect through transport port", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
    dg_surface_put_text(target, 5, 11, "N  create room (returns initial snapshot)", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
    dg_surface_put_text(target, 5, 13, "L  refresh public room list", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
    dg_surface_put_text(target, 5, 15, "W/S  select room    J  join selected room", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
    dg_surface_put_text(target, 5, 17, "8  open room page without disconnecting", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
    if (app->online.has_room) {
        char room_line[96];
        snprintf(
            room_line,
            sizeof(room_line),
            "Active room: %s (code %s)",
            app->online.room.room_name,
            app->online.room.code
        );
        dg_surface_put_text(target, 5, 19, room_line, DG_COLOR_ACCENT, DG_COLOR_PANEL, DG_STYLE_BOLD);
    }

    int list_y = 22;
    if (!app->online.has_room_list) {
        dg_surface_put_text(target, 5, list_y, "No room list fetched yet; press L", DG_COLOR_MUTED, DG_COLOR_BG, 0u);
        return;
    }
    if (app->online.room_list.entry_count == 0u) {
        dg_surface_put_text(target, 5, list_y, "No public rooms are waiting for players", DG_COLOR_MUTED, DG_COLOR_BG, 0u);
        return;
    }
    for (size_t i = 0u; i < app->online.room_list.entry_count && list_y + (int)i < target->height - 1; ++i) {
        const DgRoomListEntry *entry = &app->online.room_list.entries[i];
        char line[96];
        snprintf(
            line,
            sizeof(line),
            "%s %-6s %-24s %u/%u players",
            i == app->online.room_list_selected ? ">" : " ",
            entry->code,
            entry->room_name,
            (unsigned)entry->participant_count,
            (unsigned)entry->max_players
        );
        uint32_t foreground = i == app->online.room_list_selected ? DG_COLOR_ACCENT : DG_COLOR_TEXT;
        dg_surface_put_text(target, 5, list_y + (int)i, line, foreground, DG_COLOR_BG, 0u);
    }
}

static void dg_render_room(const DgClientApp *app, DgSurface *target)
{
    if (!app->online.has_room) {
        dg_render_heading(target, "Online Room", "No active room; connect and create one from page 7");
        return;
    }

    char subtitle[160];
    snprintf(
        subtitle,
        sizeof(subtitle),
        "%s | phase %s | seq %llu | canvas rev %llu%s",
        app->online.room.room_name,
        dg_room_phase_string(app->online.room.phase),
        (unsigned long long)app->online.room.room_seq,
        (unsigned long long)app->online.room.canvas.revision,
        app->online.needs_snapshot ? " | RESYNC NEEDED" : ""
    );
    dg_render_heading(target, "Online Room", subtitle);
    dg_render_canvas(
        target,
        &app->online.room.canvas,
        app->online.cursor_x,
        app->online.cursor_y,
        3,
        7
    );

    bool is_owner = app->online.room.owner_participant_id == app->online.self_participant_id;

    int panel_x = 54;
    if (panel_x + 28 < target->width) {
        dg_surface_box(target, (TgRecti){panel_x, 7, 28, 21}, DG_COLOR_MUTED, DG_COLOR_PANEL);
        dg_surface_put_text(target, panel_x + 2, 9, "T start", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
        dg_surface_put_text(target, panel_x + 2, 11, "Space draw / P brush", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
        dg_surface_put_text(target, panel_x + 2, 13, "G demo guess", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
        char brush[32];
        snprintf(brush, sizeof(brush), "Brush: '%c'", app->online.brushes[app->online.brush_index]);
        dg_surface_put_text(target, panel_x + 2, 15, brush, DG_COLOR_ACCENT, DG_COLOR_PANEL, DG_STYLE_BOLD);
        dg_surface_put_text(target, panel_x + 2, 17, "X leave room", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
        if (is_owner) {
            dg_surface_put_text(target, panel_x + 2, 19, "V/=/-/F configure  K kick  E end", DG_COLOR_WARN, DG_COLOR_PANEL, 0u);
        }
    }

    int status_y = target->height - 5;
    if (is_owner && status_y > 21) {
        char config_line[96];
        snprintf(
            config_line,
            sizeof(config_line),
            "Pending config: %s | max %u players (V/=/- adjust, F apply)",
            app->online.config_is_public ? "public" : "private",
            (unsigned)app->online.config_max_players
        );
        dg_surface_put_text(target, 3, status_y, config_line, DG_COLOR_WARN, DG_COLOR_BG, 0u);

        size_t kickable = dg_client_kickable_count(app);
        char kick_line[96];
        if (kickable == 0u) {
            snprintf(kick_line, sizeof(kick_line), "No other players to kick");
        } else {
            const DgParticipantView *target_participant =
                dg_client_kickable_at(app, app->online.kick_target_index);
            snprintf(
                kick_line,
                sizeof(kick_line),
                "Kick target (,/. cycle): %s",
                target_participant != NULL ? target_participant->display_name : "?"
            );
        }
        dg_surface_put_text(target, 3, status_y + 1, kick_line, DG_COLOR_WARN, DG_COLOR_BG, 0u);
    }
}

static void dg_render_placeholder(DgPage *page, DgSurface *target)
{
    char subtitle[128];
    snprintf(
        subtitle,
        sizeof(subtitle),
        "Persistent page boundary is active; feature implementation is deferred after the architecture spike"
    );
    dg_render_heading(target, dg_page_slot_title(page->slot_id), subtitle);
    dg_surface_box(target, (TgRecti){3, 7, 68, 7}, DG_COLOR_MUTED, DG_COLOR_PANEL);
    dg_surface_put_text(target, 5, 9, "This slot is intentionally a thin presentation adapter.", DG_COLOR_TEXT, DG_COLOR_PANEL, 0u);
    dg_surface_put_text(target, 5, 11, "Domain state will live outside the page when implemented.", DG_COLOR_WARN, DG_COLOR_PANEL, 0u);
}

static void dg_page_render(DgPage *page, const DgClientApp *app, DgSurface *target)
{
    dg_surface_clear(target, DG_COLOR_TEXT, DG_COLOR_BG);
    switch (page->slot_id) {
    case DG_PAGE_HELP:
        dg_render_help(target);
        break;
    case DG_PAGE_LOCAL_CANVAS:
        dg_render_local_canvas(app, target);
        break;
    case DG_PAGE_LOBBY:
        dg_render_lobby(app, target);
        break;
    case DG_PAGE_ROOM:
        dg_render_room(app, target);
        break;
    default:
        dg_render_placeholder(page, target);
        break;
    }
    page->dirty = false;
}

static const DgPageOps DG_BUILTIN_PAGE_OPS = {
    .create = dg_page_create,
    .destroy = dg_page_destroy,
    .activate = dg_page_activate,
    .deactivate = dg_page_deactivate,
    .handle_event = dg_page_handle_event,
    .update = dg_page_update,
    .render = dg_page_render
};

const DgPageOps *dg_builtin_page_ops(void)
{
    return &DG_BUILTIN_PAGE_OPS;
}
