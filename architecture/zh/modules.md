# 模块、类关系与状态所有权

[English](../en/modules.md)

## 1. 仓库布局

```text
apps/
├── draw_guess/
│   └── src/
│       ├── main.c                 # 选择 loopback 或 TCP gateway
│       ├── client/                # Shell、Context、commands/events、surface
│       ├── adapters/              # terminal、loopback、TCP client gateway
│       └── testing/
└── draw_guess_server/
    └── src/
        ├── main.c
        └── server/
            ├── server_app.[ch]    # listener、poll loop、connections、dispatcher
            └── room_manager.[ch]  # 多房间所有权与生命周期

libs/
├── draw_canvas/                   # canvas cell、patch、revision
├── draw_protocol/                 # wire DTO、header、payload codec
└── draw_room/                     # 纯权威房间 event/state/effect
```

```mermaid
flowchart LR
    ClientApp[apps/draw_guess] --> RoomLib[libs/draw_room]
    ClientApp --> ProtocolLib[libs/draw_protocol]
    ClientApp --> CanvasLib[libs/draw_canvas]
    ClientApp --> TuiLib[third_party/corestack tui]

    ServerApp[apps/draw_guess_server] --> RoomLib
    ServerApp --> ProtocolLib
    ServerApp --> CanvasLib

    RoomLib --> ProtocolLib
    RoomLib --> CanvasLib
    ProtocolLib --> CanvasLib
```

客户端仍链接 `draw_room` 只是为了保留 loopback adapter 和纯逻辑自测；TCP gateway 不调用 room runtime。

## 2. 客户端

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

每帧先调用 gateway `poll()`，将完整解码的 `DgClientEvent` 放入队列；Online reducer 更新权威客户端视图后再通知页面。TCP adapter 不持有 `DgClientApp *`，因此不能绕过 reducer 修改 Context。

TCP gateway phase：

```mermaid
stateDiagram-v2
    [*] --> Disconnected
    Disconnected --> Connecting: connect() / nonblocking connect
    Connecting --> WaitHello: socket writable + SO_ERROR=0 / send C_HELLO
    WaitHello --> Ready: receive valid S_HELLO
    Ready --> Disconnected: EOF / socket or protocol error
    Connecting --> Disconnected: connect error
```

## 3. 单事件循环服务器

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

单次 `tick()`：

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

没有任何 connection callback 并发执行。一个 tick 内接收的房间请求依次应用，所以 `DgRoom` 和 `DgRoomManager` 不需要锁。

## 4. 房间状态机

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

`DgRoomEvent` 不包含 socket；`DgRoomEffect` 不包含 file descriptor 或 SQL。Server app 将 broadcast effect 编码为 `S_ROOM_EVENT`，将 reject effect 编码为 `S_ERROR`。

## 5. Wire format

每个 frame 由固定 20 字节 header 和有界 payload 组成：

```text
0               4       6       8              12             20
+---------------+-------+-------+---------------+---------------+
| magic (u32)   | ver   | type  | payload_len   | request_id    |
+---------------+-------+-------+---------------+---------------+
| payload bytes ...                                             |
+---------------------------------------------------------------+
```

- 所有整数为 network byte order。
- 字符串为 `u16 length` 后跟非 NUL bytes；decoder 拒绝超长、截断和内嵌 NUL。
- 集合先编码有界 count；canvas decoder 在分配前校验剩余字节和 cell 数。
- 最大 payload 为 64 KiB；最大单次 draw 为 64 个 patch。
- 输入 buffer 允许 frame 被任意拆分；一轮 read 也可连续解析多个粘连 frame。

当前 codec 覆盖 hello、create room、room command、ready、draw、guess、snapshot、delta 和 error。C struct 的 padding、host endian 和指针从不进入网络。

## 6. 四个不同的版本与关联字段

| 字段 | 范围 | 用途 |
|---|---|---|
| `connection_generation` | 每次客户端重连 | 丢弃旧 socket 的迟到事件 |
| `request_id` | 每个客户端请求 | 把响应/拒绝关联到发起操作；主动广播为 0 |
| `room_seq` | 每个房间 | 检测广播重复或缺口，驱动恢复 |
| canvas `revision` | 每个房间画布 | 乐观并发校验和 draw patch 原子提交 |

它们不能互相替代：一次 request 可能导致 room broadcast；非画布事件会增加 `room_seq` 但不增加 canvas revision。
