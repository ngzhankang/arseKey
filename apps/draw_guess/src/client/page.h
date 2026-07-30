#ifndef DRAW_GUESS_CLIENT_PAGE_H
#define DRAW_GUESS_CLIENT_PAGE_H

#include "client/messages.h"
#include "client/surface.h"

typedef struct DgClientApp DgClientApp;

typedef enum DgPageSlotId {
    DG_PAGE_HELP = 0,
    DG_PAGE_DOCUMENTS,
    DG_PAGE_LOCAL_CANVAS,
    DG_PAGE_RULES,
    DG_PAGE_PROFILE,
    DG_PAGE_TERMINAL,
    DG_PAGE_LOBBY,
    DG_PAGE_ROOM,
    DG_PAGE_SETTINGS,
    DG_PAGE_SLOT_COUNT
} DgPageSlotId;

typedef enum DgPageLifetime {
    DG_PAGE_ALWAYS = 0,
    DG_PAGE_LAZY_PERSISTENT,
    DG_PAGE_RECREATE
} DgPageLifetime;

typedef struct DgInputFrame {
    int requested_page;
    int move_x;
    int move_y;
    bool quit;
    bool draw;
    bool clear;
    bool next_brush;
    bool connect;
    bool create_room;
    bool list_rooms;
    bool join_room;
    bool start;
    bool guess;
    bool toggle_visibility;
    int max_players_delta;
    bool configure_submit;
    int kick_cycle;
    bool kick;
    bool leave_room;
    bool end_game;
} DgInputFrame;

typedef struct DgPage DgPage;

typedef struct DgPageOps {
    bool (*create)(DgPage *page, DgClientApp *app);
    void (*destroy)(DgPage *page, DgClientApp *app);
    void (*activate)(DgPage *page, DgClientApp *app);
    void (*deactivate)(DgPage *page, DgClientApp *app);
    void (*handle_event)(DgPage *page, DgClientApp *app, const DgClientEvent *event);
    void (*update)(DgPage *page, DgClientApp *app, const DgInputFrame *input);
    void (*render)(DgPage *page, const DgClientApp *app, DgSurface *target);
} DgPageOps;

struct DgPage {
    const DgPageOps *ops;
    DgPageSlotId slot_id;
    uint64_t instance_id;
    void *state;
    bool initialized;
    bool active;
    bool dirty;
};

typedef struct DgPageSlot {
    DgPage page;
    DgPageLifetime lifetime;
    bool enabled;
} DgPageSlot;

const DgPageOps *dg_builtin_page_ops(void);
const char *dg_page_slot_title(DgPageSlotId slot);

#endif
