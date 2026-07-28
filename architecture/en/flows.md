# Client ↔ Server Interaction Flows

[中文](../zh/flows.md)

## 1. Interaction principles

Client and Server communicate only through the framed protocol and do not share in-memory objects:

```mermaid
flowchart LR
    Page[Client Page] -->|intent| Command[Client command]
    Command --> Gateway[DgOnlineGateway]
    Gateway -->|encode frame| TCP[(TCP byte stream)]
    TCP -->|framing + decode| Connection[Server connection]
    Connection --> Dispatcher[Server dispatcher]
    Dispatcher -->|immutable event| Room[DgRoom authority]
    Room -->|effects| Dispatcher
    Dispatcher -->|encode response/broadcast| TCP
    TCP -->|framing + decode| Gateway
    Gateway --> Event[Client event queue]
    Event --> Reducer[Online Context reducer]
    Reducer --> Page
```

- A client page expresses only connect, create, ready, start, draw, and guess intent.
- The TCP gateway owns bytes and messages but does not decide whether a game action is legal.
- A server connection owns framing, connection phase, and connection-to-room binding.
- `DgRoom` is the sole game authority for drawer identity, phase, revision, glyph policy, and scoring validation.
- The client updates its authoritative room view only after receiving a server snapshot or delta.

Starting the client with `--tcp 127.0.0.1 7777` only selects the TCP adapter. It does not connect automatically. The user must open page 7 and press `C` to call `connect()`.

## 2. Important client-internal flows

### 2.1 Startup, composition, and shutdown

```mermaid
flowchart TD
    Start[Process start] --> Args[Parse CLI arguments]
    Args --> Mode{Execution mode}
    Mode -->|self-test| SelfTest[Run in-process architecture checks]
    Mode -->|tcp-self-test| TcpTest[Run headless TCP integration]
    Mode -->|interactive| TuiInit[Initialize TUI at 100 x 32]
    TuiInit --> GatewayChoice{TCP option present?}
    GatewayChoice -->|no| Loopback[Initialize loopback gateway]
    GatewayChoice -->|yes| TcpGateway[Initialize nonblocking TCP gateway]
    Loopback --> AppInit[Initialize DgClientApp]
    TcpGateway --> AppInit
    AppInit --> OwnedState[Create contexts, queues, canvas and three surfaces]
    OwnedState --> Slots[Register nine page slots]
    Slots --> HelpPage[Create and activate Help page]
    HelpPage --> FirstRender[Render initial composite surface]
    FirstRender --> FrameLoop[Read input, run frame, present and sleep]
    FrameLoop --> Running{app.running and present succeeded?}
    Running -->|yes| FrameLoop
    Running -->|no| DestroyApp[Destroy pages, events, snapshots and surfaces]
    DestroyApp --> DestroyGateway[Destroy selected gateway]
    DestroyGateway --> TuiShutdown[Shutdown TUI and exit]
```

Only `main.c`, the composition root, selects the loopback or TCP adapter. `DgClientApp` stores only a `DgOnlineGateway` port, so both modes use exactly the same pages, commands, events, reducer, and rendering path. Supplying `--tcp` alone does not connect; a Lobby input command still initiates the connection.

### 2.2 Per-frame execution order

```mermaid
sequenceDiagram
    participant ClientMain as Client main
    participant Terminal as Terminal adapter
    participant App as DgClientApp
    participant Gateway as Online gateway
    participant Queues as Command and event queues
    participant Page as Active page
    participant Reducer as Online reducer
    participant Renderer as Surface compositor

    ClientMain->>Terminal: read terminal state
    Terminal-->>ClientMain: DgInputFrame
    ClientMain->>App: frame(input)
    App->>Gateway: poll(events)
    Gateway-->>Queues: enqueue decoded transport events if available
    App->>Queues: pump pending commands, then pending events
    loop each pending event
        Queues->>Reducer: reduce event into Context
        Reducer-->>Page: notify every initialized page
    end
    App->>Queues: enqueue quit or page-switch shell command
    App->>Queues: pump shell commands
    App->>Page: update(input)
    Page->>Queues: enqueue page-scoped commands
    App->>Queues: pump page commands, then generated events
    App->>Renderer: render page surface and chrome surface
    Renderer->>Renderer: blit into final surface
    Renderer-->>ClientMain: final surface
    ClientMain->>Terminal: present final surface
```

This ordering puts network events into the authoritative client view before the current frame's input. A shell page switch completes before page `update()`, so the current `active_slot` always interprets subsequent input. A loopback command may synchronously generate an event that the second pump consumes in the same frame. A TCP command usually only enters the output buffer, with its response arriving through `poll()` in a later frame.

### 2.3 Switching the nine page slots

The current implementation maps digits `1`–`9` to the nine fixed F-page slots from the design:

```mermaid
flowchart TD
    Key[Digit 1 through 9 clicked] --> InputFrame[Set requested_page]
    InputFrame --> ShellCommand[Enqueue SWITCH_PAGE command]
    ShellCommand --> Validate{Target slot valid and enabled?}
    Validate -->|no| Reject[Return invalid result]
    Validate -->|yes| Same{Already active?}
    Same -->|yes| NoOp[Keep current page]
    Same -->|no| Deactivate[Deactivate current page]
    Deactivate --> Lifetime{Current lifetime is recreate?}
    Lifetime -->|yes| Destroy[Destroy current page instance]
    Lifetime -->|no| Keep[Keep persistent page state]
    Destroy --> Initialized{Target initialized?}
    Keep --> Initialized
    Initialized -->|no| Create[Create target and assign instance ID]
    Initialized -->|yes| Select[Set active_slot]
    Create --> Select
    Select --> Activate[Activate target page and mark dirty]
    Activate --> Status[Update global status line]
    Status --> PageUpdate[Run target page update in the same frame]
```

Help uses `ALWAYS`; all other current slots use `LAZY_PERSISTENT`. A page is created on first access, then its instance and domain-external state survive deactivation. The switcher supports the `RECREATE` branch, but no current slot selects it. Switching pages neither disconnects TCP nor destroys the active room in `OnlineContext`.

### 2.4 Normal input, commands, and rendering

```mermaid
flowchart LR
    Keys[Keyboard state] --> TerminalMap[Terminal input mapping]
    TerminalMap --> Input[DgInputFrame]
    Input --> ActivePage[Active page update]

    subgraph PageScope[Page-scoped interpretation]
        ActivePage -->|Local Canvas| LocalCommands[Move, draw, clear or brush command]
        ActivePage -->|Lobby| LobbyCommands[Connect or create-room command]
        ActivePage -->|Online Room| RoomCommands[Move, draw, brush, ready, start or guess command]
    end

    LocalCommands --> CommandQueue[Command queue with request ID]
    LobbyCommands --> CommandQueue
    RoomCommands --> CommandQueue
    CommandQueue --> Dispatcher[Central command dispatcher]
    Dispatcher -->|offline command| OfflineContext[Offline Context and canvas]
    Dispatcher -->|online local command| OnlineContext[Online Context cursor or brush]
    Dispatcher -->|online remote command| Gateway[Online gateway]
    Gateway -->|later snapshot, delta or error| EventQueue[Event queue]
    EventQueue --> Reducer[Reducer]
    Reducer --> OnlineContext
    OfflineContext --> Render[Active page render]
    OnlineContext --> Render
    Render --> PageSurface[Page surface]
    PageSurface --> Composite[Blit page, then chrome]
    Composite --> FinalSurface[Final surface]
    FinalSurface --> Present[Terminal present]
```

The terminal adapter fills every input flag, but only the active page interprets its relevant fields. For example, `C` means clear on Local Canvas and connect in Lobby; inactive pages do not receive `update()`. Pages submit typed commands only. All state mutations are centralized in the dispatcher or reducer. Online draw has no prediction, so the canvas changes only after the gateway produces an authoritative delta.

| Input | Shell/active-page interpretation |
|---|---|
| `1`–`9` | Shell switches the fixed page slot |
| `Q` / `Esc` | Shell submits quit |
| Arrow keys / `WASD` | Local Canvas or Online Room moves its cursor |
| `Space` / `Enter` | Local Canvas writes a local cell, or Online Room submits draw |
| `P` | Local Canvas or Online Room selects the next brush |
| `C` | Local Canvas clears; Lobby connects |
| `N` | Lobby creates a room |
| `R` / `T` / `G` | Online Room readies, starts, or submits the demo guess |

## 3. Message matrix

| Client → Server | Server → Client | Semantics |
|---|---|---|
| `C_HELLO(display_name)` | `S_HELLO(connection_id, account_id)` | Completes protocol handshake and moves the connection from `WAIT_HELLO` to `READY` |
| `C_CREATE_ROOM(rules)` | `S_ROOM_SNAPSHOT` | Atomically creates a room, joins its creator, and returns the initial complete view |
| `C_PLAYER_READY(room_id, ready)` | `S_ROOM_EVENT(READY_CHANGED)` | Broadcasts within the room and increments `room_seq` |
| `C_START_GAME(room_id)` | `S_ROOM_EVENT(ROUND_STARTED)` | Validates owner/all-ready, clears the canvas, and enters drawing |
| `C_DRAW_OPERATION(room_id, op)` | `S_ROOM_EVENT(DRAW_APPLIED)` | Atomically validates and applies patches, then broadcasts the normalized operation |
| `C_SUBMIT_GUESS(room_id, text)` | `S_ROOM_EVENT` or `S_ERROR` | Broadcasts a correct guess result; rejects an invalid identity, phase, or answer |
| Any illegal request | `S_ERROR(code, authoritative_revision, message)` | Request-correlated error that does not mutate authoritative state |

The server already defines list/join message types, but this round did not add room-list or join client behavior, so the dispatcher does not expose those operations yet.

## 4. TCP connect and HELLO

```mermaid
sequenceDiagram
    actor User
    participant Page as Client Lobby Page
    participant App as DgClientApp
    participant GW as TCP Gateway
    participant ServerLoop as Server poll loop
    participant Conn as Server Connection

    User->>Page: press C
    Page->>App: ONLINE_CONNECT command #1
    App->>GW: connect(request_id=1)
    GW->>GW: socket(O_NONBLOCK)
    GW->>ServerLoop: connect in progress
    ServerLoop->>Conn: accept, phase=WAIT_HELLO
    GW->>GW: poll writable and SO_ERROR=0
    GW->>Conn: C_HELLO, request_id=1
    Conn->>Conn: decode and printable-name validation
    Conn->>Conn: phase=READY, assign temporary identity
    Conn-->>GW: S_HELLO, request_id=1
    GW->>App: ONLINE_CONNECTED event, generation=N
    App->>App: reducer sets OnlineContext=CONNECTED
    App-->>Page: render connected status
```

A successful TCP connect does not mean the protocol is ready. The gateway enters `READY` only after a valid `S_HELLO`. Before that point, create/draw and similar calls produce a client-side rejection event.

On socket EOF, poll error, or payload-decode failure, the gateway closes the socket and emits `ONLINE_DISCONNECTED(generation=N)`. The reducer uses generation to prevent an old connection event from overwriting newer connection state.

## 5. Creating a room

```mermaid
sequenceDiagram
    actor User
    participant Page as Lobby Page
    participant App as Client App
    participant GW as TCP Gateway
    participant Conn as Server Connection
    participant Mgr as Room Manager
    participant Room as DgRoom

    User->>Page: press N
    Page->>App: ONLINE_CREATE_ROOM command #2
    App->>GW: create_room(request_id=2)
    GW->>Conn: C_CREATE_ROOM(rules), request_id=2
    Conn->>Conn: verify phase=READY and no current room
    Conn->>Mgr: create(account, display_name, rules)
    Mgr->>Mgr: validate limits, allocate room_id
    Mgr->>Room: init and submit PLAYER_JOIN event
    Room-->>Mgr: PLAYER_JOINED effect, room_seq=1
    Mgr->>Room: build snapshot
    Mgr-->>Conn: binding(room_id, participant_id) and snapshot
    Conn->>Conn: store connection.room_id/participant_id
    Conn-->>GW: S_ROOM_SNAPSHOT, request_id=2
    GW->>App: ROOM_SNAPSHOT event
    App->>App: deep-copy snapshot into OnlineContext
    App-->>Page: room becomes available
```

Creating a room and joining its creator form one server transaction. The client does not need to send another join request. If snapshot encoding or room creation fails, the connection must not expose a half-initialized client state.

## 6. Ready and Start: a response is also a broadcast

```mermaid
sequenceDiagram
    participant A as Client A
    participant Server as Server event loop
    participant Room as Room Runtime
    participant B as Client B

    A->>Server: C_PLAYER_READY, request_id=10
    Server->>Server: validate A connection-room binding
    Server->>Room: PLAYER_READY(A)
    Room->>Room: update state, increment room_seq
    Room-->>Server: BROADCAST READY_CHANGED
    Server-->>A: S_ROOM_EVENT, request_id=10, room_seq=K
    Server-->>B: S_ROOM_EVENT, request_id=0, room_seq=K

    A->>Server: C_START_GAME, request_id=11
    Server->>Room: START_REQUEST(A)
    Room->>Room: verify owner and all ready, clear canvas
    Room-->>Server: BROADCAST ROUND_STARTED
    Server-->>A: S_ROOM_EVENT, request_id=11, room_seq=K_next
    Server-->>B: S_ROOM_EVENT, request_id=0, room_seq=K_next
```

For the requester, one `S_ROOM_EVENT` is both state confirmation and room broadcast. The server preserves the original `request_id` for the requester and uses `request_id=0` for other participants. Every participant sees the same `room_seq`.

## 7. Successful draw path

```mermaid
sequenceDiagram
    actor Drawer
    participant Page as Room Page
    participant Client as Online Context
    participant GW as TCP Gateway
    participant Conn as Server Connection
    participant Room as DgRoom
    participant Peers as Other clients

    Drawer->>Page: draw at cursor
    Page->>Client: ONLINE_DRAW command
    Client->>Client: increment op_id, expected_revision=current canvas revision
    Client->>GW: draw(op), request_id=20
    GW->>Conn: C_DRAW_OPERATION(room_id, op)
    Conn->>Conn: verify bound room_id
    Conn->>Room: DRAW_OPERATION(participant_id, op)
    Room->>Room: verify drawing phase and drawer identity
    Room->>Room: validate all patches and glyph policy
    Room->>Room: atomic apply, increment canvas_revision and room_seq
    Room-->>Conn: BROADCAST effect with accepted patches
    Conn-->>GW: S_ROOM_EVENT, request_id=20
    Conn-->>Peers: S_ROOM_EVENT, request_id=0
    GW->>Client: ROOM_DELTA event
    Client->>Client: require seq=next(current)
    Client->>Client: apply patches, require revision=server revision
    Client-->>Page: render authoritative canvas
```

The current TCP implementation does not perform client prediction, so a sent patch appears only after the server delta arrives. Future prediction may write only a display canvas; the authoritative canvas must still change only through server events.

## 8. Draw/request rejection path

```mermaid
sequenceDiagram
    participant Client
    participant Server
    participant Room

    Client->>Server: C_DRAW_OPERATION, request_id=21, expected_revision=7
    Server->>Room: DRAW_OPERATION
    Room->>Room: current revision is 9, do not mutate
    Room-->>Server: REJECT effect(revision=9)
    Server-->>Client: S_ERROR, request_id=21, authoritative_revision=9
    Client->>Client: REQUEST_REJECTED event
    Client->>Client: if local revision != 9, mark needs_snapshot
```

A rejection is not a room broadcast, does not increment `room_seq`, and does not mutate the canvas. Typical causes include a mismatched connection binding, a non-drawer drawing, an invalid phase, stale revision, out-of-bounds patches, or a glyph outside the ruleset.

## 9. Room sequence handling

```mermaid
flowchart TD
    Receive[Receive S_ROOM_EVENT seq] --> Compare{compare current_seq}
    Compare -->|seq <= current| Duplicate[Ignore duplicate]
    Compare -->|seq = current + 1| Apply[Apply delta]
    Apply --> Revision{canvas revision matches?}
    Revision -->|yes| Commit[Commit new seq]
    Revision -->|no| Resync[needs_snapshot=true]
    Compare -->|seq > current + 1| Resync
    Resync --> Resume[Planned: C_RESUME_ROOM room_id,last_seq]
    Resume --> Choice{events retained?}
    Choice -->|yes| Replay[Replay missing events]
    Choice -->|no| Snapshot[Replace with S_ROOM_SNAPSHOT]
```

The reducer implements duplicate/contiguous/gap classification. `C_RESUME_ROOM` and the server event ring do not exist yet, so a current gap only sets `needs_snapshot`.

## 10. TCP fragmentation and coalescing

TCP is a byte stream and does not preserve message boundaries. Both endpoints use the same loop:

```mermaid
flowchart TD
    Read[recv bytes into bounded buffer] --> Header{at least 20 bytes?}
    Header -->|no| Wait[wait for next readable event]
    Header -->|yes| Validate[decode header; validate magic/version/type/length]
    Validate --> Complete{header + payload complete?}
    Complete -->|no| Wait
    Complete -->|yes| Dispatch[decode exactly one payload and dispatch]
    Dispatch --> Shift[memmove remaining bytes]
    Shift --> Header
```

One frame may span several `recv()` calls, while one `recv()` may contain several frames. A decoder must consume exactly one payload; trailing bytes, truncated strings, and invalid counts are rejected.

## 11. Disconnect

```mermaid
sequenceDiagram
    participant Client
    participant Conn as Server Connection
    participant Manager as Room Manager
    participant Room
    participant Peers

    Client-xConn: EOF / socket error
    Conn->>Conn: close fd, remove connection ownership
    Conn->>Manager: PLAYER_LEAVE(room_id, participant_id)
    Manager->>Room: serial leave event
    Room-->>Manager: PLAYER_LEFT broadcast effect
    Manager-->>Peers: S_ROOM_EVENT connected=false
    Manager->>Manager: if no connected participants, destroy room slot
```

Switching pages does not trigger this flow. Only socket disconnect, or a future explicit `LEAVE_ROOM` command, changes participant connection state.

## 12. Ordering within a server tick

One `poll()` tick may report several ready connections. The server processes connection slots in order and frames within each connection in arrival order. Each frame completes room-event application and effect queuing before the next frame. A room therefore has one deterministic total event order.

The output queue is also nonblocking. When `send()` returns `EAGAIN`, unsent bytes remain for the next `POLLOUT`. A connection fails when its queue reaches the hard limit instead of growing memory without bound.
