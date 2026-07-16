# ASCII Draw-and-Guess: current code architecture plan

## 1. Overall runtime structure

```text
┌──────────────────────── CLIENT ─────────────────────────┐
│                                                        │
│  Platform/Input                                        │
│       │                                                │
│       ▼                                                │
│  Client Shell                                          │
│  ├── F1-F9 Page Slots                                  │
│  ├── Overlay Stack                                     │
│  ├── Global Status                                     │
│  └── Command/Event Router                              │
│       │                         │                      │
│       ▼                         ▼                      │
│  Offline Domain             Online Domain              │
│  ├── Local Documents        ├── Session                │
│  ├── Local Canvas           ├── Lobby                  │
│  ├── Local Persona          ├── Active Room            │
│  └── Config/Files           └── Room Canvas            │
│                                                        │
│  Page Surfaces -> Compositor -> Terminal/Window        │
└─────────────────────────┬──────────────────────────────┘
                          │ TLS/TCP
                          ▼
┌──────────────────────── SERVER ─────────────────────────┐
│                                                        │
│  Connection Manager                                    │
│       │                                                │
│  Protocol Dispatcher                                   │
│       ├── Auth Module                                   │
│       ├── Lobby Module                                  │
│       ├── Room Manager                                  │
│       ├── Profile/History Module                        │
│       └── Persistence Module                            │
│                                                        │
│  Room Manager                                          │
│       ├── Room Runtime A                               │
│       ├── Room Runtime B                               │
│       └── Room Runtime N                               │
│                                                        │
│  Repository Interface -> SQLite                        │
└────────────────────────────────────────────────────────┘
```

---

# 2. Recommended repository structure

It is recommended to keep the client, the server, and the shared protocol in a single repository, but the client and the server should not share business-state structures directly.

```text
ascii-draw-game/
├── CMakeLists.txt
├── cmake/
│
├── shared/
│   ├── base/
│   │   ├── types.h
│   │   ├── result.h
│   │   ├── limits.h
│   │   ├── allocator.h
│   │   ├── logging.h
│   │   ├── time_util.h
│   │   └── byte_buffer.h
│   │
│   ├── protocol/
│   │   ├── protocol.h
│   │   ├── message_header.h
│   │   ├── message_types.h
│   │   ├── protocol_limits.h
│   │   ├── protocol_encode.c
│   │   ├── protocol_decode.c
│   │   └── generated/
│   │
│   └── canvas_primitives/
│       ├── cell.h
│       ├── cell_buffer.c
│       ├── clipping.c
│       ├── raster_line.c
│       ├── raster_rect.c
│       └── dirty_region.c
│
├── client/
│   ├── main.c
│   ├── client_app.c
│   ├── client_app.h
│   │
│   ├── shell/
│   ├── runtime/
│   ├── graphics/
│   ├── platform/
│   ├── offline/
│   ├── online/
│   ├── pty/
│   ├── config/
│   └── workers/
│
├── server/
│   ├── main.c
│   ├── server_app.c
│   ├── server_app.h
│   │
│   ├── net/
│   ├── protocol/
│   ├── auth/
│   ├── lobby/
│   ├── room/
│   ├── profile/
│   ├── history/
│   ├── persistence/
│   ├── admin/
│   └── workers/
│
├── tests/
│   ├── unit/
│   ├── integration/
│   ├── protocol/
│   ├── replay/
│   └── fuzz/
│
└── tools/
    ├── account_admin/
    ├── ruleset_validator/
    ├── prompt_importer/
    └── protocol_dump/
```

---

# 3. Main client code structure

## 3.1 Client Shell

The Shell owns application-level lifecycle; it contains no canvas, room, or account business logic.

```text
client/shell/
├── shell.c
├── shell.h
├── function_router.c
├── page_registry.c
├── page_slots.c
├── overlay_stack.c
├── global_status.c
├── shell_command.c
└── shell_event.c
```

Main responsibilities:

```text
F1-F9 page switching
page creation and destruction
overlay management
global shortcuts
quit flow
theme switching
online status display
forwarding of unhandled events
```

### Page-slot definitions

```c
typedef enum client_page_slot_id {
    CLIENT_PAGE_F1_HELP = 0,
    CLIENT_PAGE_F2_DOCUMENTS,
    CLIENT_PAGE_F3_LOCAL_CANVAS,
    CLIENT_PAGE_F4_PROMPTS_RULES,
    CLIENT_PAGE_F5_LOCAL_PROFILE,
    CLIENT_PAGE_F6_TERMINAL,
    CLIENT_PAGE_F7_ONLINE_LOBBY,
    CLIENT_PAGE_F8_ONLINE_ROOM,
    CLIENT_PAGE_F9_SETTINGS,

    CLIENT_PAGE_SLOT_COUNT
} client_page_slot_id_t;
```

The page assigned to a slot can be changed in configuration, but at runtime there are always nine fixed slots.

---

## 3.2 Page runtime

```text
client/runtime/
├── page.h
├── page_slot.c
├── page_runtime.c
├── page_event.c
├── page_command.c
├── input_frame.c
├── input_router.c
├── event_queue.c
└── request_tracker.c
```

### Page interface

A page implements only a small set of fixed entry points; it does not use fine-grained widget callbacks.

```c
typedef struct client_app client_app_t;
typedef struct client_page client_page_t;
typedef struct cell_surface cell_surface_t;
typedef struct input_frame input_frame_t;
typedef struct client_event client_event_t;

typedef struct client_page_ops {
    bool (*create)(
        client_page_t *page,
        client_app_t *app,
        const void *argument
    );

    void (*destroy)(
        client_page_t *page,
        client_app_t *app
    );

    void (*activate)(
        client_page_t *page,
        client_app_t *app
    );

    void (*deactivate)(
        client_page_t *page,
        client_app_t *app
    );

    void (*handle_event)(
        client_page_t *page,
        client_app_t *app,
        const client_event_t *event
    );

    void (*update)(
        client_page_t *page,
        client_app_t *app,
        const input_frame_t *input,
        double delta_seconds
    );

    void (*render)(
        client_page_t *page,
        const client_app_t *app,
        cell_surface_t *target
    );
} client_page_ops_t;
```

### Page instance

```c
typedef struct client_page {
    const client_page_ops_t *ops;

    client_page_slot_id_t slot_id;
    uint64_t instance_id;

    void *state;

    uint16_t logical_width;
    uint16_t logical_height;

    bool initialized;
    bool active;
    bool dirty;
} client_page_t;
```

### Page slot

```c
typedef enum page_lifetime_policy {
    PAGE_LIFETIME_ALWAYS,
    PAGE_LIFETIME_LAZY_PERSISTENT,
    PAGE_LIFETIME_RECREATE
} page_lifetime_policy_t;

typedef struct page_slot {
    client_page_t *page;
    const client_page_ops_t *ops;

    page_lifetime_policy_t lifetime;

    bool enabled;
    bool initialized;
} page_slot_t;
```

---

## 3.3 Client main object

```c
typedef struct client_app {
    bool running;

    struct {
        page_slot_t slots[CLIENT_PAGE_SLOT_COUNT];
        client_page_slot_id_t active_slot;
        overlay_stack_t overlays;
    } shell;

    struct {
        input_frame_t current;
        input_frame_t previous;
    } input;

    struct {
        compositor_t compositor;
        cell_surface_t final_surface;
    } graphics;

    offline_context_t offline;
    online_context_t online;
    pty_context_t pty;

    client_config_t config;

    client_event_queue_t event_queue;
    client_command_queue_t command_queue;

    io_worker_handle_t io_worker;
    storage_worker_handle_t storage_worker;

    uint64_t next_request_id;
} client_app_t;
```

---

# 4. Client offline domain

The offline domain has no automatic synchronization relationship with the server.

```text
client/offline/
├── offline_context.c
├── offline_command.c
├── offline_event.c
│
├── documents/
│   ├── document_index.c
│   ├── local_document.c
│   ├── document_format.c
│   ├── document_history.c
│   └── document_service.c
│
├── canvas/
│   ├── local_canvas_controller.c
│   ├── local_canvas_tools.c
│   ├── local_canvas_history.c
│   └── local_canvas_export.c
│
├── profile/
│   ├── local_persona.c
│   └── local_persona_file.c
│
├── prompts/
│   ├── local_prompt_set.c
│   ├── local_ruleset.c
│   └── ruleset_file.c
│
└── pages/
    ├── documents_page.c
    ├── local_canvas_page.c
    ├── local_profile_page.c
    └── prompts_page.c
```

## Offline context

```c
typedef struct offline_context {
    local_document_index_t document_index;

    local_document_t *active_document;
    local_document_id_t active_document_id;

    local_persona_t persona;

    local_prompt_library_t prompt_library;
    local_ruleset_library_t ruleset_library;

    char data_root[PATH_MAX];
    char config_root[PATH_MAX];
    char history_root[PATH_MAX];
} offline_context_t;
```

## Local document

```c
typedef uint64_t local_document_id_t;

typedef struct local_document {
    local_document_id_t id;

    char name[128];
    char source_path[PATH_MAX];

    uint16_t width;
    uint16_t height;
    canvas_cell_t *cells;

    local_canvas_history_t history;

    uint64_t revision;
    bool modified;
    bool has_backing_file;
} local_document_t;
```

A local document does not contain:

```text
server room ID
account ID
server sequence
pending network operation
online score
remote ownership
```

---

# 5. Client online domain

```text
client/online/
├── online_context.c
├── online_command.c
├── online_event.c
│
├── connection/
│   ├── connection_state.c
│   ├── reconnect_policy.c
│   └── server_endpoint.c
│
├── session/
│   ├── online_session.c
│   ├── credential_file.c
│   └── account_cache.c
│
├── lobby/
│   ├── lobby_model.c
│   ├── room_directory.c
│   └── room_creation_model.c
│
├── room/
│   ├── active_room.c
│   ├── room_canvas.c
│   ├── room_prediction.c
│   ├── room_chat.c
│   └── room_player_list.c
│
└── pages/
    ├── online_lobby_page.c
    ├── online_room_page.c
    └── online_account_overlay.c
```

## Online context

```c
typedef struct online_context {
    online_connection_t connection;
    online_session_t session;

    lobby_state_t lobby;
    active_room_t room;

    server_capabilities_t capabilities;

    uint64_t connection_generation;
    uint64_t session_generation;
} online_context_t;
```

## Connection state

```c
typedef enum online_connection_phase {
    ONLINE_DISCONNECTED,
    ONLINE_CONNECTING,
    ONLINE_TLS_HANDSHAKE,
    ONLINE_PROTOCOL_HANDSHAKE,
    ONLINE_CONNECTED,
    ONLINE_RECONNECTING,
    ONLINE_CONNECTION_FAILED
} online_connection_phase_t;

typedef struct online_connection {
    online_connection_phase_t phase;

    server_endpoint_t endpoint;

    uint64_t connection_id;
    uint64_t last_received_message_id;

    double last_receive_time;
    double last_ping_time;

    char failure_message[256];
} online_connection_t;
```

## Session state

```c
typedef enum online_auth_phase {
    AUTH_NONE,
    AUTH_RESUMING,
    AUTH_LOGGING_IN,
    AUTH_REGISTERING,
    AUTH_AUTHENTICATED,
    AUTH_EXPIRED,
    AUTH_FAILED
} online_auth_phase_t;

typedef struct online_session {
    online_auth_phase_t phase;

    uint64_t account_id;
    char account_name[64];
    char display_name[64];

    char session_token[256];
    uint64_t expires_at_unix_ms;

    bool token_loaded_from_file;
} online_session_t;
```

## Lobby state

```c
typedef struct lobby_room_summary {
    uint64_t room_id;

    char room_name[96];

    uint8_t player_count;
    uint8_t max_players;

    bool is_private;
    bool game_started;

    uint32_t ruleset_flags;
} lobby_room_summary_t;

typedef struct lobby_state {
    lobby_room_summary_t *rooms;
    size_t room_count;
    size_t room_capacity;

    uint64_t directory_revision;

    bool list_loading;
    char error_message[256];
} lobby_state_t;
```

## Online room

```c
typedef enum client_room_phase {
    CLIENT_ROOM_NONE,
    CLIENT_ROOM_JOINING,
    CLIENT_ROOM_WAITING,
    CLIENT_ROOM_STARTING,
    CLIENT_ROOM_DRAWING,
    CLIENT_ROOM_ROUND_RESULT,
    CLIENT_ROOM_MATCH_RESULT,
    CLIENT_ROOM_LEAVING
} client_room_phase_t;

typedef struct active_room {
    uint64_t room_id;
    client_room_phase_t phase;

    uint64_t current_server_seq;
    uint64_t snapshot_generation;

    room_player_view_t players[16];
    uint8_t player_count;

    uint64_t self_participant_id;
    uint64_t drawer_participant_id;

    uint64_t phase_deadline_unix_ms;

    client_room_canvas_t canvas;
    pending_draw_queue_t pending_draws;

    room_chat_buffer_t chat;

    bool needs_snapshot;
} active_room_t;
```

## Online canvas

```c
typedef struct client_room_canvas {
    uint16_t width;
    uint16_t height;

    canvas_cell_t *authoritative_cells;
    canvas_cell_t *display_cells;

    uint64_t authoritative_revision;

    glyph_policy_t glyph_policy;
    color_policy_t color_policy;
    tool_policy_t tool_policy;
} client_room_canvas_t;
```

Where:

* `authoritative_cells` is the server-confirmed state.
* `display_cells` may overlay locally predicted, not-yet-confirmed operations.
* The display state is reconstructed after a server confirmation or snapshot arrives.

---

# 6. Client graphics and compositing structure

```text
client/graphics/
├── cell_surface.c
├── cell_surface.h
├── draw_text.c
├── draw_box.c
├── compositor.c
├── plane.c
├── dirty_region.c
└── viewport.c
```

## Character cell

```c
typedef struct canvas_cell {
    uint32_t glyph;

    uint16_t foreground;
    uint16_t background;
    uint16_t attributes;
} canvas_cell_t;
```

## Surface

```c
typedef struct cell_surface {
    uint16_t width;
    uint16_t height;

    canvas_cell_t *cells;

    dirty_region_list_t dirty_regions;
    bool full_redraw;
} cell_surface_t;
```

## Plane

```c
typedef enum cell_blend_mode {
    CELL_BLEND_TRANSPARENT,
    CELL_BLEND_GLYPH,
    CELL_BLEND_BACKGROUND,
    CELL_BLEND_OPAQUE
} cell_blend_mode_t;

typedef struct compositor_plane {
    cell_surface_t *surface;

    int destination_x;
    int destination_y;

    rect_t source_rect;
    rect_t clip_rect;

    int z_index;

    bool visible;
    bool accepts_input;
} compositor_plane_t;
```

---

# 7. Client thread model

```text
┌──────────────────────── UI THREAD ────────────────────────┐
│ poll input                                                │
│ drain events                                              │
│ update active page                                        │
│ dispatch commands                                         │
│ render dirty pages                                        │
│ compose                                                   │
│ present                                                   │
└───────────────▲──────────────────────▲─────────────────────┘
                │ events               │ events
                │                      │
┌───────────────┴──────────┐  ┌────────┴───────────────────┐
│ NETWORK/IO WORKER        │  │ STORAGE WORKER             │
│                          │  │                            │
│ TCP/TLS                  │  │ config read/write          │
│ protocol framing         │  │ local document files       │
│ reconnect                │  │ export/history files       │
│ heartbeat                │  │ atomic file replacement    │
└──────────────────────────┘  └────────────────────────────┘
```

All pages, client business state, and canvases are owned by the UI thread.

The network thread must not directly modify:

```text
online_context_t
active_room_t
client_page_t
cell_surface_t
```

The network thread may only post decoded events.

---

# 8. Main server code structure

```text
server/
├── main.c
├── server_app.c
├── server_config.c
│
├── net/
│   ├── listener.c
│   ├── connection.c
│   ├── connection_manager.c
│   ├── tls_context.c
│   ├── input_buffer.c
│   ├── output_queue.c
│   └── rate_limiter.c
│
├── protocol/
│   ├── server_dispatch.c
│   ├── request_context.c
│   ├── response_builder.c
│   └── protocol_errors.c
│
├── auth/
│   ├── auth_service.c
│   ├── account_service.c
│   ├── registration_pow.c
│   ├── password_auth.c
│   ├── session_service.c
│   └── auth_limits.c
│
├── lobby/
│   ├── lobby_service.c
│   ├── room_directory.c
│   ├── room_creation.c
│   └── invitation.c
│
├── room/
│   ├── room_manager.c
│   ├── room_runtime.c
│   ├── room_state.c
│   ├── room_event.c
│   ├── room_rules.c
│   ├── room_canvas.c
│   ├── room_scoring.c
│   ├── room_timer.c
│   ├── room_snapshot.c
│   └── room_replay.c
│
├── profile/
│   ├── profile_service.c
│   └── profile_validation.c
│
├── history/
│   ├── match_service.c
│   ├── result_builder.c
│   └── artwork_store.c
│
├── persistence/
│   ├── repository.h
│   ├── sqlite/
│   │   ├── sqlite_database.c
│   │   ├── account_repository.c
│   │   ├── session_repository.c
│   │   ├── profile_repository.c
│   │   ├── ruleset_repository.c
│   │   └── match_repository.c
│   └── migrations/
│
├── workers/
│   ├── worker_pool.c
│   ├── auth_job.c
│   ├── persistence_job.c
│   └── job_completion.c
│
└── admin/
    ├── admin_command.c
    ├── moderation.c
    └── metrics.c
```

---

# 9. Server main object

```c
typedef struct server_app {
    server_config_t config;

    event_loop_t event_loop;

    tls_context_t tls;
    connection_manager_t connections;

    auth_service_t auth;
    lobby_service_t lobby;
    room_manager_t rooms;
    profile_service_t profiles;
    match_service_t matches;

    repository_bundle_t repositories;

    worker_pool_t workers;
    completion_queue_t completions;

    server_metrics_t metrics;

    bool shutting_down;
} server_app_t;
```

---

# 10. Server connection structure

```c
typedef uint64_t server_connection_id_t;

typedef enum connection_phase {
    CONNECTION_TLS_HANDSHAKE,
    CONNECTION_PROTOCOL_HANDSHAKE,
    CONNECTION_UNAUTHENTICATED,
    CONNECTION_AUTHENTICATED,
    CONNECTION_CLOSING
} connection_phase_t;

typedef struct server_connection {
    server_connection_id_t id;

    socket_handle_t socket;
    tls_connection_t tls;

    connection_phase_t phase;

    byte_buffer_t input_buffer;
    message_parser_t parser;
    output_queue_t output;

    uint64_t account_id;
    uint64_t session_id;
    uint64_t participant_id;
    uint64_t active_room_id;

    double connected_at;
    double last_receive_at;
    double last_send_at;

    connection_rate_limit_t rate_limit;

    uint64_t generation;
    bool close_requested;
} server_connection_t;
```

`active_room_id` is only the room the connection is currently bound to; it does not mean the room player's lifecycle depends entirely on the connection.

---

# 11. Authentication-related structures

## Account

```c
typedef enum account_state {
    ACCOUNT_ACTIVE,
    ACCOUNT_SUSPENDED,
    ACCOUNT_BANNED,
    ACCOUNT_DELETED
} account_state_t;

typedef struct account_record {
    uint64_t account_id;

    char login_name[64];
    account_state_t state;

    uint64_t created_at_unix_ms;
    uint64_t updated_at_unix_ms;
} account_record_t;
```

## Credential

```c
typedef struct password_credential {
    uint64_t account_id;

    uint8_t password_hash[256];
    size_t password_hash_length;

    uint64_t changed_at_unix_ms;
} password_credential_t;
```

## Session

```c
typedef struct session_record {
    uint64_t session_id;
    uint64_t account_id;

    uint8_t token_hash[64];

    uint64_t created_at_unix_ms;
    uint64_t expires_at_unix_ms;
    uint64_t revoked_at_unix_ms;

    bool revoked;
} session_record_t;
```

The server database stores only the hash of the token, not the raw token the client actually holds.

---

# 12. Lobby and room directory

```c
typedef enum room_visibility {
    ROOM_PUBLIC,
    ROOM_PRIVATE
} room_visibility_t;

typedef struct room_directory_entry {
    uint64_t room_id;

    char room_name[96];

    room_visibility_t visibility;

    uint8_t player_count;
    uint8_t max_players;

    bool started;
    bool joinable;

    uint64_t ruleset_id;
    uint64_t created_by_account_id;
} room_directory_entry_t;
```

```c
typedef struct room_directory {
    hash_map_t rooms_by_id;

    uint64_t revision;
} room_directory_t;
```

Increment `revision` each time the room list changes.

---

# 13. Server room structure

## Room state

```c
typedef enum server_room_phase {
    ROOM_PHASE_WAITING,
    ROOM_PHASE_COUNTDOWN,
    ROOM_PHASE_DRAWING,
    ROOM_PHASE_ROUND_RESULT,
    ROOM_PHASE_MATCH_RESULT,
    ROOM_PHASE_CLOSING
} server_room_phase_t;
```

## Player

```c
typedef enum participant_connection_state {
    PARTICIPANT_CONNECTED,
    PARTICIPANT_DISCONNECTED,
    PARTICIPANT_LEFT
} participant_connection_state_t;

typedef struct room_participant {
    uint64_t participant_id;
    uint64_t account_id;

    server_connection_id_t connection_id;
    participant_connection_state_t connection_state;

    char display_name[64];

    uint32_t score;
    bool ready;
    bool guessed_current_prompt;

    uint64_t disconnected_at_unix_ms;
} room_participant_t;
```

## Room canvas

```c
typedef struct server_room_canvas {
    uint16_t width;
    uint16_t height;

    canvas_cell_t *cells;

    uint64_t revision;
} server_room_canvas_t;
```

## Room runtime

```c
#define SERVER_MAX_ROOM_PLAYERS 16

typedef struct room_runtime {
    uint64_t room_id;

    char room_name[96];

    server_room_phase_t phase;

    room_participant_t participants[SERVER_MAX_ROOM_PLAYERS];
    uint8_t participant_count;

    uint64_t owner_participant_id;
    uint64_t drawer_participant_id;

    room_rules_t rules;
    server_room_canvas_t canvas;

    uint64_t current_prompt_id;
    char current_prompt[128];

    uint32_t round_index;
    uint32_t total_rounds;

    uint64_t phase_deadline_unix_ms;

    uint64_t next_event_seq;
    room_event_ring_t recent_events;

    room_event_queue_t input_events;

    room_replay_buffer_t replay;

    bool directory_dirty;
    bool result_persisted;
    bool closing;
} room_runtime_t;
```

---

# 14. Room manager

```c
typedef struct room_manager {
    hash_map_t rooms_by_id;

    uint64_t next_room_id;
    uint64_t next_participant_id;

    size_t active_room_count;
    size_t active_player_count;

    room_directory_t directory;
} room_manager_t;
```

Key interface:

```c
room_create_result_t room_manager_create(
    room_manager_t *manager,
    const room_create_request_t *request
);

room_join_result_t room_manager_join(
    room_manager_t *manager,
    uint64_t room_id,
    uint64_t account_id,
    server_connection_id_t connection_id
);

void room_manager_submit_event(
    room_manager_t *manager,
    uint64_t room_id,
    const room_event_t *event
);

void room_manager_tick(
    room_manager_t *manager,
    uint64_t now_unix_ms
);
```

---

# 15. Room events

A client request cannot modify room structures directly; it must first be converted into a room event.

```c
typedef enum room_event_type {
    ROOM_EVENT_PLAYER_JOIN,
    ROOM_EVENT_PLAYER_RECONNECT,
    ROOM_EVENT_PLAYER_DISCONNECT,
    ROOM_EVENT_PLAYER_LEAVE,

    ROOM_EVENT_PLAYER_READY,
    ROOM_EVENT_START_REQUEST,

    ROOM_EVENT_DRAW_OPERATION,
    ROOM_EVENT_GUESS_SUBMITTED,
    ROOM_EVENT_CHAT_SUBMITTED,

    ROOM_EVENT_PHASE_TIMEOUT,
    ROOM_EVENT_CLOSE_REQUEST
} room_event_type_t;
```

```c
typedef struct room_event {
    room_event_type_t type;

    uint64_t room_id;
    uint64_t participant_id;

    uint64_t received_at_unix_ms;
    uint64_t client_request_id;

    union {
        draw_operation_t draw;
        guess_submission_t guess;
        chat_submission_t chat;
    } data;
} room_event_t;
```

All room events enter serially through:

```c
void room_runtime_apply_event(
    room_runtime_t *room,
    const room_event_t *event,
    room_effect_list_t *effects
);
```

`room_runtime_apply_event()` does not send sockets directly and does not write to the database directly; instead it produces effects.

---

# 16. Room effects

```c
typedef enum room_effect_type {
    ROOM_EFFECT_SEND_TO_PLAYER,
    ROOM_EFFECT_BROADCAST,
    ROOM_EFFECT_UPDATE_DIRECTORY,
    ROOM_EFFECT_PERSIST_MATCH,
    ROOM_EFFECT_CLOSE_ROOM
} room_effect_type_t;

typedef struct room_effect {
    room_effect_type_t type;

    uint64_t room_id;
    uint64_t participant_id;

    protocol_message_t message;
} room_effect_t;
```

This approach lets room logic be unit-tested and replayed independently of the network.

---

# 17. Server threads and ownership

The recommended monolithic server uses:

```text
EVENT LOOP THREAD
    owns:
        connections
        lobby directory
        room manager
        all room states
        timers
        output queues

WORKER POOL
    owns per-job temporary data:
        password hashing
        password verification
        SQLite blocking calls
        large ruleset validation
        replay compression
```

Illustration:

```text
┌──────────────────────── EVENT LOOP ──────────────────────────┐
│                                                             │
│ accept connections                                          │
│ parse protocol                                              │
│ dispatch requests                                           │
│ enqueue room events                                         │
│ apply room events                                            │
│ process timers                                               │
│ broadcast messages                                           │
│ drain worker completions                                     │
└────────────────────▲──────────────────────┬──────────────────┘
                     │ completion           │ jobs
                     │                      ▼
              ┌──────┴────────────────────────────┐
              │          WORKER POOL              │
              │                                   │
              │ password hashing                  │
              │ DB queries/writes                 │
              │ compression                       │
              └───────────────────────────────────┘
```

Worker threads must not hold:

```text
server_connection_t *
room_runtime_t *
room_manager_t *
```

When submitting a job, copy the necessary inputs; on completion, locate the target by ID and generation.

---

# 18. Protocol message header

```c
#define PROTOCOL_MAGIC 0x4153474Du

typedef struct protocol_header {
    uint32_t magic;
    uint16_t protocol_version;
    uint16_t message_type;

    uint32_t payload_length;

    uint64_t request_id;
} protocol_header_t;
```

Messages the server broadcasts on its own initiative may use:

```text
request_id = 0
```

A client request and its response use the same `request_id`.

---

# 19. Main protocol messages

## Connection and authentication

```text
C_HELLO
S_HELLO

C_REGISTER_CHALLENGE_REQUEST
S_REGISTER_CHALLENGE

C_REGISTER
S_REGISTER_RESULT

C_LOGIN
S_LOGIN_RESULT

C_RESUME_SESSION
S_RESUME_SESSION_RESULT

C_LOGOUT
S_LOGOUT_RESULT
```

## Lobby

```text
C_LIST_ROOMS
S_ROOM_LIST

C_CREATE_ROOM
S_CREATE_ROOM_RESULT

C_JOIN_ROOM
S_JOIN_ROOM_RESULT

C_LEAVE_ROOM
S_LEAVE_ROOM_RESULT

S_ROOM_DIRECTORY_DELTA
```

## Room

```text
S_ROOM_SNAPSHOT
S_ROOM_EVENT

C_PLAYER_READY
C_START_GAME

C_DRAW_OPERATION
S_DRAW_ACCEPTED
S_DRAW_REJECTED

C_SUBMIT_GUESS
S_GUESS_RESULT

C_SEND_CHAT
S_CHAT_MESSAGE

C_RESUME_ROOM
S_RESUME_ROOM_RESULT
```

## Profile and history

```text
C_GET_PROFILE
S_PROFILE

C_UPDATE_PROFILE
S_UPDATE_PROFILE_RESULT

C_LIST_MATCHES
S_MATCH_LIST

C_GET_MATCH
S_MATCH_DETAIL
```

---

# 20. Room event sequence numbers

The server maintains an independent, monotonically increasing sequence number per room:

```text
room_seq = 1001 PLAYER_JOINED
room_seq = 1002 PLAYER_READY_CHANGED
room_seq = 1003 ROUND_STARTED
room_seq = 1004 DRAW_APPLIED
```

Broadcast structure:

```c
typedef struct server_room_event_message {
    uint64_t room_id;
    uint64_t room_seq;

    uint16_t event_type;

    byte_view_t event_payload;
} server_room_event_message_t;
```

Client requirements:

```text
received seq == current_seq + 1:
    apply normally

received seq <= current_seq:
    treat as a duplicate, ignore

received seq > current_seq + 1:
    mark needs_snapshot
    request recovery or a full snapshot
```

---

# 21. Typical sequence 1: start the client and stay offline

```text
User                Client Shell        Offline Domain       File Worker
 │                       │                    │                   │
 │ start client          │                    │                   │
 ├──────────────────────>│                    │                   │
 │                       │ load config        │                   │
 │                       ├───────────────────────────────────────>│
 │                       │                    │                   │
 │                       │<───────────────────────────────────────┤
 │                       │ create page slots  │                   │
 │                       │ initialize F1/F9   │                   │
 │                       │                    │                   │
 │ press F2              │                    │                   │
 ├──────────────────────>│ activate F2        │                   │
 │                       ├───────────────────>│ list local files  │
 │                       │                    ├──────────────────>│
 │                       │                    │<──────────────────┤
 │                       │<───────────────────┤ document list     │
```

No network connection is started during this process.

---

# 22. Typical sequence 2: connect and log in

```text
User       F7 Lobby Page    Online Core    Network Worker      Server
 │               │              │                │               │
 │ press F7      │              │                │               │
 ├──────────────>│              │                │               │
 │               │ CONNECT      │                │               │
 │               ├─────────────>│                │               │
 │               │              ├───────────────>│ TCP/TLS       │
 │               │              │                ├──────────────>│
 │               │              │                │<──────────────┤
 │               │              │<───────────────┤ connected     │
 │               │<─────────────┤                │               │
 │               │              │                │               │
 │ enter login   │              │                │               │
 ├──────────────>│ LOGIN        │                │               │
 │               ├─────────────>│                │               │
 │               │              ├───────────────>│ C_LOGIN       │
 │               │              │                ├──────────────>│
 │               │              │                │               │ verify in worker
 │               │              │                │<──────────────┤
 │               │              │<───────────────┤ S_LOGIN_RESULT
 │               │<─────────────┤ authenticated  │               │
 │ lobby shown   │              │                │               │
```

Inside the server:

```text
Connection
    │ C_LOGIN
    ▼
Protocol Dispatcher
    │ validate message
    ▼
Auth Service
    │ submit password verification job
    ▼
Worker Pool
    │ verify hash
    ▼
Completion Queue
    │ create session
    ▼
Session Repository
    │
    ▼
S_LOGIN_RESULT
```

---

# 23. Typical sequence 3: resume an existing session

```text
Client                Server Connection       Auth Service      Session Repo
  │                           │                    │                 │
  │ C_RESUME_SESSION          │                    │                 │
  ├──────────────────────────>│                    │                 │
  │                           ├───────────────────>│ hash token      │
  │                           │                    ├────────────────>│
  │                           │                    │<────────────────┤
  │                           │                    │ validate expiry │
  │                           │<───────────────────┤ account/session │
  │<──────────────────────────┤ S_RESUME_RESULT    │                 │
```

The raw token is not stored directly as a database lookup key; the server computes the token hash first.

---

# 24. Typical sequence 4: fetch the room list

```text
F7 Page           Online Core       Server Lobby       Room Directory
   │                   │                 │                   │
   │ refresh           │                 │                   │
   ├──────────────────>│ C_LIST_ROOMS    │                   │
   │                   ├────────────────>│                   │
   │                   │                 ├──────────────────>│
   │                   │                 │<──────────────────┤ snapshot
   │                   │<────────────────┤ S_ROOM_LIST       │
   │<──────────────────┤ update model    │                   │
```

The response includes:

```text
directory_revision
room summaries
pagination cursor, optional
```

While connected, the client can also receive:

```text
S_ROOM_DIRECTORY_DELTA
```

---

# 25. Typical sequence 5: create a room

```text
Creator       F7 Page       Online Core       Server Lobby      Room Manager
   │             │               │                 │                 │
   │ create      │               │                 │                 │
   ├────────────>│               │                 │                 │
   │             │ C_CREATE_ROOM │                 │                 │
   │             ├──────────────>│                 │                 │
   │             │               ├────────────────>│ validate        │
   │             │               │                 ├────────────────>│
   │             │               │                 │<────────────────┤ room_id
   │             │               │                 │ add participant │
   │             │               │<────────────────┤ result          │
   │             │<──────────────┤                 │                 │
   │ switch F8   │               │                 │                 │
```

The create-success response should directly include:

```text
room_id
participant_id
initial room snapshot
```

This avoids the client sending an extra join request after creation.

---

# 26. Typical sequence 6: join a room

```text
Player       F7 Page      Online Core       Server Lobby      Room Runtime
  │              │             │                 │                 │
  │ join room    │             │                 │                 │
  ├─────────────>│             │                 │                 │
  │              │ C_JOIN_ROOM │                 │                 │
  │              ├────────────>│                 │                 │
  │              │             ├────────────────>│ validate room   │
  │              │             │                 ├────────────────>│ JOIN event
  │              │             │                 │                 │ apply event
  │              │             │                 │<────────────────┤ snapshot
  │              │             │<────────────────┤ JOIN_RESULT     │
  │              │<────────────┤ active room     │                 │
  │ switch F8    │             │                 │                 │
  │              │             │                 │                 │
Other players    │             │<──────────────────────────────────┤
receive S_ROOM_EVENT: PLAYER_JOINED
```

---

# 27. Typical sequence 7: player ready and game start

```text
Player A Client       Server Room       Player B Client
      │                    │                    │
      │ C_PLAYER_READY     │                    │
      ├───────────────────>│                    │
      │                    │ validate           │
      │                    │ update ready       │
      │<───────────────────┤ S_ROOM_EVENT       │
      │                    ├───────────────────>│
      │                    │ READY_CHANGED      │
      │                    │                    │
      │ C_START_GAME       │                    │
      ├───────────────────>│                    │
      │                    │ verify owner       │
      │                    │ verify readiness   │
      │                    │ choose drawer      │
      │                    │ choose prompt      │
      │                    │ reset canvas       │
      │<───────────────────┤ ROUND_STARTED      │
      │                    ├───────────────────>│
```

The round-start message sent to the drawer may include the full prompt.

To other players, only send:

```text
prompt length
prompt category
masked prompt
```

---

# 28. Typical sequence 8: online draw operation

```text
Drawer Page       Online Core       Server Room       Other Clients
    │                  │                 │                  │
    │ mouse draw       │                 │                  │
    │ local validate   │                 │                  │
    │ create op #42    │                 │                  │
    ├─────────────────>│ C_DRAW_OP       │                  │
    │ render prediction│                 │                  │
    │                  ├────────────────>│                  │
    │                  │                 │ verify drawer    │
    │                  │                 │ verify phase     │
    │                  │                 │ verify glyph     │
    │                  │                 │ apply canvas     │
    │                  │                 │ room_seq++       │
    │                  │<────────────────┤ DRAW_ACCEPTED    │
    │<─────────────────┤ confirm op #42  │                  │
    │                  │                 ├─────────────────>│
    │                  │                 │ ROOM_EVENT DRAW  │
```

Recommended draw operation:

```c
typedef struct draw_cell_patch {
    uint16_t x;
    uint16_t y;

    canvas_cell_t cell;
} draw_cell_patch_t;

typedef struct draw_operation {
    uint64_t client_operation_id;
    uint64_t expected_canvas_revision;

    draw_cell_patch_t *patches;
    uint16_t patch_count;
} draw_operation_t;
```

Server limits:

```text
patch_count upper bound
coordinate bounds
character-set rules
color rules
operation frequency
message size
current drawer identity
current round state
```

Server confirmation:

```text
client_operation_id
new_canvas_revision
room_seq
normalized patches
```

`normalized patches` is used so the server can normalize colors, attributes, or invalid characters.

---

# 29. Draw rejected

```text
Client                 Server
  │ C_DRAW_OPERATION      │
  ├──────────────────────>│
  │                       │ expected revision mismatch
  │<──────────────────────┤ S_DRAW_REJECTED
  │                       │ reason
  │                       │ authoritative revision
  │ C_RESUME_ROOM         │
  ├──────────────────────>│
  │<──────────────────────┤ snapshot or missing events
```

After the client receives a rejection:

1. Delete or mark the corresponding predicted operation.
2. Reconstruct the display canvas from the authoritative canvas.
3. If the revision does not match, request incremental events or a full snapshot.

---

# 30. Typical sequence 9: submit a guess

```text
Guesser Client       Server Room       Drawer Client       Other Clients
      │                   │                  │                    │
      │ C_SUBMIT_GUESS    │                  │                    │
      ├──────────────────>│                  │                    │
      │                   │ normalize text   │                    │
      │                   │ compare prompt   │                    │
      │                   │ assign score     │                    │
      │<──────────────────┤ GUESS_RESULT     │                    │
      │                   ├─────────────────>│ PLAYER_GUESSED      │
      │                   ├──────────────────────────────────────>│
```

An incorrect guess is not necessarily broadcast verbatim; depending on the rules, it may be:

```text
returned only to the guesser
broadcast as a normal chat message
broadcast as a fuzzy hint
```

The correct answer must not be revealed early, in a message, to clients that have not yet guessed it.

---

# 31. Typical sequence 10: round timeout

```text
Server Event Loop       Room Runtime        Clients          Persistence
       │                     │                  │                  │
       │ timer expired       │                  │                  │
       ├────────────────────>│                  │                  │
       │                     │ apply timeout    │                  │
       │                     │ reveal prompt    │                  │
       │                     │ calculate score  │                  │
       │                     │ phase=result     │                  │
       │                     ├─────────────────>│ ROUND_RESULT     │
       │                     │                  │                  │
       │ next timer          │                  │                  │
       ├────────────────────>│ NEXT_ROUND       │                  │
```

At the end of a match:

```text
Room Runtime
    │ build immutable match result
    ▼
Persistence Job
    │
    ▼
SQLite transaction
    │
    ▼
Completion event
```

A persistence failure must not block broadcasting the room's final result, but it must:

```text
log the failure
retry a limited number of times
keep the pending result in memory
raise an administrator alert
```

---

# 32. Typical sequence 11: temporary disconnect and recovery

```text
Client             Server Connection       Room Runtime
  │                        │                     │
  │ connection lost        │                     │
  │                        │ disconnect event    │
  │                        ├────────────────────>│
  │                        │                     │ mark disconnected
  │                        │                     │ retain participant
  │                        │                     │ start grace timer
  │                                               
  │ reconnect                                     │
  ├───────────────────────>│                     │
  │ C_RESUME_SESSION       │                     │
  ├───────────────────────>│                     │
  │<───────────────────────┤ session resumed     │
  │ C_RESUME_ROOM          │                     │
  │ room_id,last_seq       ├────────────────────>│
  │                        │                     │ rebind connection
  │                        │                     │ compare last_seq
  │<───────────────────────┤ missing events      │
  │          or            │                     │
  │<───────────────────────┤ full snapshot       │
```

After the reconnect window expires:

```text
PARTICIPANT_DISCONNECTED
    -> PARTICIPANT_LEFT
```

The specific behavior is decided by the rules:

* Leave immediately.
* Retain until the round ends.
* Allow reconnection for a number of seconds.
* Transfer room ownership to the next player.

---

# 33. Typical sequence 12: leave the online page but stay connected

When the client switches from F8 to F3, it does not necessarily leave the room.

```text
F8 Room Page       Client Shell       Online Core       Server
     │                  │                  │                │
     │ press F3         │                  │                │
     ├─────────────────>│ deactivate F8    │                │
     │                  │ activate F3      │                │
     │                  │                  │                │
     │                  │ room remains active               │
     │                  │ online events continue            │
```

At this point:

* The online domain keeps receiving room events.
* The F8 page is inactive but its state keeps updating.
* The global status bar shows the current round time and connection state.
* When the current player is the drawer, you may block leaving, pop up a confirmation, or allow it to continue in the background, depending on product rules.

Actually leaving the room must send:

```text
C_LEAVE_ROOM
```

rather than relying on a page switch.

---

# 34. Event routing

Client events are recommended to be split by domain:

```c
typedef enum client_event_domain {
    CLIENT_EVENT_SHELL,
    CLIENT_EVENT_OFFLINE,
    CLIENT_EVENT_ONLINE,
    CLIENT_EVENT_PTY
} client_event_domain_t;
```

```c
typedef struct client_event {
    client_event_domain_t domain;
    uint16_t type;

    uint64_t request_id;
    uint64_t generation;

    void *payload;
    void (*destroy_payload)(void *);
} client_event_t;
```

Routing rules:

```text
Shell events:
    handled directly by the Shell

Offline events:
    the Offline Context handles them first
    then the relevant current page

Online events:
    the Online Context updates authoritative client state first
    then F7/F8 or an Overlay refreshes the display

PTY events:
    the PTY Context updates
    the F6 page refreshes
```

A page must not be the sole receiver of network events. Otherwise, online state would be lost after switching pages.

---

# 35. Command categories

```c
typedef enum client_command_domain {
    CLIENT_COMMAND_SHELL,
    CLIENT_COMMAND_OFFLINE,
    CLIENT_COMMAND_ONLINE,
    CLIENT_COMMAND_PTY
} client_command_domain_t;
```

Typical commands:

```text
SHELL_SWITCH_PAGE
SHELL_OPEN_OVERLAY
SHELL_QUIT

OFFLINE_OPEN_DOCUMENT
OFFLINE_SAVE_DOCUMENT
OFFLINE_EXPORT_DOCUMENT

ONLINE_CONNECT
ONLINE_LOGIN
ONLINE_LIST_ROOMS
ONLINE_CREATE_ROOM
ONLINE_JOIN_ROOM
ONLINE_DRAW
ONLINE_GUESS
ONLINE_LEAVE_ROOM

PTY_CREATE_SESSION
PTY_SEND_INPUT
PTY_CLOSE_SESSION
```

---

# 36. Server request-handling flow

All network requests go uniformly through:

```text
bytes received
    │
    ▼
message framing
    │
    ▼
protocol decode
    │
    ▼
basic validation
    │
    ├── message length
    ├── protocol version
    ├── connection phase
    └── rate limit
    │
    ▼
request dispatcher
    │
    ├── auth handler
    ├── lobby handler
    ├── room handler
    └── profile/history handler
```

The room handler does not modify the room directly:

```text
room protocol request
    │
    ▼
validate connection binding
    │
    ▼
construct room_event_t
    │
    ▼
room event queue
    │
    ▼
room_runtime_apply_event()
```

---

# 37. Interfaces to stabilize first

The most worthwhile things to fix in the first phase are not all the pages, but the following interfaces:

## Client-internal

```text
client_page_ops_t
client_event_t
client_command_t
cell_surface_t
online_context_t
active_room_t
```

## Client-to-server

```text
protocol_header_t
login and session-resume messages
room snapshot message
room event message
draw operation
room sequence rules
error response format
```

## Server-internal

```text
room_event_t
room_effect_t
room_runtime_apply_event()
repository interfaces
worker completion message
```

---

# 38. Recommended first-pass implementation order

```text
1. shared/canvas_primitives
2. shared/protocol framing
3. client graphics + compositor
4. client page runtime + F-key router
5. offline local canvas
6. server connection manager
7. server protocol dispatcher
8. server basic auth
9. server lobby and room creation
10. room state machine
11. online F7/F8 pages
12. draw operation and room event sequence
13. guesses, timer and scoring
14. reconnect and snapshots
15. server persistence
```

P0 may skip, for now:

```text
friend system
complex personal profile pages
dynamic plugins
cross-server accounts
online/offline canvas import
full event-replay download
complex permission system
cross-process room migration
```

---

# 39. Final dependency boundaries

```text
CLIENT

pages
  │
  ▼
shell / offline context / online context
  │
  ▼
commands and events
  │
  ▼
workers and adapters
  │
  ▼
platform / files / network


SERVER

network
  │
  ▼
protocol dispatcher
  │
  ├── auth service
  ├── lobby service
  ├── room manager
  └── history/profile services
          │
          ▼
      repositories
```

Forbidden direct dependencies include:

```text
client page -> socket
client page -> file descriptor
client online room -> local document
server network connection -> SQLite SQL statement
server room state machine -> socket send
server worker thread -> room_runtime_t pointer
```

The core of the overall structure is:

```text
Client:
    pages are the display and interaction entry points
    Contexts are the client's business state
    Workers are the executors of blocking I/O

Server:
    Connection is transport state
    Account/Session is identity state
    Room Runtime is the authoritative game state
    Repository is the persistence boundary
```
