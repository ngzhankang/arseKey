# Modules, Class Relationships, and State Ownership

[中文](../zh/modules.md)

## 1. Repository layout

```text
apps/
├── draw_guess/
│   └── src/
│       ├── main.c                 # selects loopback or TCP gateway
│       ├── client/                # Shell, Context, commands/events, surfaces
│       ├── adapters/              # terminal, loopback, TCP client gateway
│       └── testing/
└── draw_guess_server/
    └── src/
        ├── main.c
        └── server/
            ├── server_app.[ch]    # listener, poll loop, connections, dispatcher
            └── room_manager.[ch]  # multi-room ownership and lifecycle

libs/
├── draw_canvas/                   # canvas cells, patches, revision
├── draw_protocol/                 # wire DTOs, header, payload codecs
└── draw_room/                     # pure authoritative room event/state/effect
```

```mermaid
flowchart LR
    ClientApp[apps/draw_guess] --> RoomLib[libs/draw_room]
    ClientApp --> ProtocolLib[libs/draw_protocol]
    ClientApp --> CanvasLib[libs/draw_canvas]
    ClientApp --> TuiLib[libs/tui]

    ServerApp[apps/draw_guess_server] --> RoomLib
    ServerApp --> ProtocolLib
    ServerApp --> CanvasLib

    RoomLib --> ProtocolLib
    RoomLib --> CanvasLib
    ProtocolLib --> CanvasLib
```

The client still links `draw_room` only to retain the loopback adapter and pure-logic self-tests. The TCP gateway does not call the room runtime.

## 2. Client

```mermaid
classDiagram
    class DgClientApp {
        +slots[9] DgPageSlot
        +offline DgOfflineContext
        +online DgOnlineContext
        +commands DgCommandQueue
        +events DgEventQueue
        +gateway DgOnlineGateway
        +frame(input)
        +reduce_event(event)
    }

    class DgOnlineGateway {
        +ops DgOnlineGatewayOps*
        +state void*
        +poll(events)
        +connect(request_id)
        +create_room(request_id)
        +set_ready(request_id, ready)
        +start_room(request_id)
        +draw(request_id, operation)
        +guess(request_id, text)
    }

    class DgTcpGateway {
        +socket_fd int
        +phase DgTcpGatewayPhase
        +generation uint64
        +room_id uint64
        +input buffer
        +output buffer
    }

    class DgLoopbackGateway {
        +room DgRoom
        +connected bool
    }

    class DgOnlineContext {
        +connection_phase
        +connection_generation
        +room DgRoomSnapshot
        +needs_snapshot bool
    }

    DgClientApp o-- DgOnlineGateway
    DgClientApp *-- DgOnlineContext
    DgTcpGateway ..|> DgOnlineGateway : adapter ops
    DgLoopbackGateway ..|> DgOnlineGateway : adapter ops
```

Each frame calls gateway `poll()` first and places fully decoded `DgClientEvent` objects in the queue. The Online reducer updates the authoritative client view before notifying pages. The TCP adapter does not retain a `DgClientApp *`, so it cannot bypass the reducer to mutate Context.

TCP gateway phases:

```mermaid
stateDiagram-v2
    [*] --> Disconnected
    Disconnected --> Connecting: connect() / nonblocking connect
    Connecting --> WaitHello: socket writable + SO_ERROR=0 / send C_HELLO
    WaitHello --> Ready: receive valid S_HELLO
    Ready --> Disconnected: EOF / socket or protocol error
    Connecting --> Disconnected: connect error
```

## 3. Single-event-loop server

```mermaid
classDiagram
    class DgServerApp {
        +listener_fd int
        +connections[32] DgServerConnection
        +rooms DgRoomManager
        +tick(timeout_ms)
        +run(stop_flag)
    }

    class DgServerConnection {
        +socket_fd int
        +phase WAIT_HELLO|READY
        +connection_id uint64
        +account_id uint64
        +room_id uint64
        +participant_id uint64
        +input bounded buffer
        +output bounded buffer
    }

    class DgRoomManager {
        +rooms[32] DgManagedRoom
        +next_room_id uint64
        +directory_revision uint64
        +create()
        +find()
        +submit()
        +close_if_empty()
    }

    class DgRoom {
        +phase DgRoomPhase
        +participants[16]
        +canvas DgCanvas
        +next_event_seq uint64
        +apply_event(event, effects)
    }

    DgServerApp *-- DgServerConnection
    DgServerApp *-- DgRoomManager
    DgRoomManager *-- DgRoom
```

One `tick()`:

```mermaid
flowchart TD
    Poll[poll listener + active connections] --> Accept[accept until EAGAIN]
    Poll --> Read[recv until EAGAIN]
    Read --> Frames[extract zero or more complete frames]
    Frames --> Dispatch[validate phase + decode + binding check]
    Dispatch --> RoomEvent[construct DgRoomEvent]
    RoomEvent --> Apply[room_manager_submit]
    Apply --> Effects[interpret effects]
    Effects --> Queue[append framed responses/broadcasts]
    Poll --> Flush[send queued bytes until EAGAIN]
    Poll --> Close[handle EOF/error -> PLAYER_LEAVE -> reclaim empty room]
```

No connection callbacks execute concurrently. Room requests received during a tick are applied in order, so `DgRoom` and `DgRoomManager` need no locks.

## 4. Room state machine

```mermaid
stateDiagram-v2
    [*] --> Waiting
    Waiting --> Waiting: join / ready
    Waiting --> Drawing: owner start + all ready
    Drawing --> Drawing: accepted draw
    Drawing --> RoundResult: correct guess / timeout
    RoundResult --> Drawing: next round (planned)
    RoundResult --> MatchResult: last round (planned)
    MatchResult --> Closing
    Closing --> [*]
```

`DgRoomEvent` contains no socket, and `DgRoomEffect` contains no file descriptor or SQL. The server app encodes broadcast effects as `S_ROOM_EVENT` and reject effects as `S_ERROR`.

## 5. Wire format

Every frame has a fixed 20-byte header and a bounded payload:

```text
0               4       6       8              12             20
+---------------+-------+-------+---------------+---------------+
| magic (u32)   | ver   | type  | payload_len   | request_id    |
+---------------+-------+-------+---------------+---------------+
| payload bytes ...                                             |
+---------------------------------------------------------------+
```

- All integers use network byte order.
- A string is `u16 length` followed by non-NUL bytes. The decoder rejects oversize, truncated, and embedded-NUL input.
- Collections start with a bounded count. The canvas decoder validates remaining bytes and cell count before allocation.
- Maximum payload is 64 KiB; one draw contains at most 64 patches.
- Input buffers allow frames to be split at arbitrary points, and one read may parse several coalesced frames.

Current codecs cover hello, create room, room command, ready, draw, guess, snapshot, delta, and error. C struct padding, host endian, and pointers never enter the wire format.

## 6. Four distinct version and correlation fields

| Field | Scope | Purpose |
|---|---|---|
| `connection_generation` | Each client reconnect | Discards late events from an old socket |
| `request_id` | Each client request | Correlates a response or rejection with the initiating operation; unsolicited broadcasts use 0 |
| `room_seq` | Each room | Detects duplicate or missing broadcasts and drives recovery |
| Canvas `revision` | Each room canvas | Optimistic concurrency validation and atomic draw-patch commit |

They are not interchangeable. One request may cause a room broadcast; a non-canvas event increments `room_seq` without incrementing canvas revision.



classDiagram

    class Player {

        -id: String

        -name: String

        -currentRoomCode: String

    }


    class GameRule {

        -isMonochrome: bool

        
-maxDrawingSubmitSeconds: int

        -maxPromptSubmitSeconds:
int

    }


    GameRule "1" --o "1" 
RoomConfig

    class RoomConfig {

        -maxPlayers: int

        -isPublic: bool

        -roomName: String

    }


    Player "1" --> "0..*" 
Submission

    class Submission 
<<Interface>> {

        -owner: Player

    }


    Drawing ..|> Submission

    class Drawing {

        -content: DrawingContent

    }


    Prompt ..|> Submission

    class Prompt {

        -content: String

    }



    Submission "0..*" --* "1" 
Thread

    class Thread {

        -submissions: 
Submission[]


        +getLastSubmission() 
Submission

        
+appendSubmission(submission: 
Submission)

    }


    class SubmissionType 
<<Enumeration>> {

        DRAWING

        PROMPT

    }


    Thread "1..*" --* "1" 
GameSession

    GameRule "1" --o "1" 
GameSession

    Player "1..*" --> "1" 
GameSession

    class GameSession {

        -rule: GameRule

        -round: int

        -threads: Thread[]

        -players: Player[]


        +getGallery() Thread[]

        
+getThreadThisRound(player: 
Player) Thread

        
+getSubmissionTypeThisRound() 
SubmissionType

        +advanceRound()

    }


    Player "1..*" --o "1" Room

    RoomConfig "1" --* "1" Room

    GameSession "0..1" --* "1" 
Room

    class Room {

        -config: RoomConfig

        -players: Player[]

        -host: Player

        -isWaiting: bool

        -code: String

        +activeGameSession: 
GameSession


        +acceptPlayer(player)

        +removePlayer(player)

        +startGame()

        +endGame()

        +appointRandomHost()

    }


    Room "0..*" --* "1" RoomList

    class RoomList {

        -rooms: Room[]


        +getRoom(code) Room

        +getPublicRoomsList() 
Room[]

    }