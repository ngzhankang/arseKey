# Client ↔ Server 交互流程

[English](../en/flows.md)

## 1. 交互总原则

Client 和 Server 只通过 framed protocol 通信，不共享内存对象：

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

- Client page 只表达“连接、创建、ready、start、draw、guess”等意图。
- TCP gateway 负责字节和消息，不决定游戏是否合法。
- Server connection 负责 framing、连接 phase 和 connection-room binding。
- `DgRoom` 是唯一游戏权威，负责画者、阶段、revision、字符规则和计分校验。
- Client 只有收到 Server snapshot/delta 后，才更新 authoritative room view。

当前客户端不会启动时自动联网。以 `--tcp 127.0.0.1 7777` 启动只是选择 TCP adapter；用户到第 7 页按 `C` 后才调用 `connect()`。

## 2. Client 内部重要流程

### 2.1 启动、composition 与退出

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

Composition root 只在 `main.c` 选择 loopback 或 TCP adapter。`DgClientApp` 只保存 `DgOnlineGateway` port，因此两种模式共用完全相同的页面、command、event、reducer 和 render 流程。仅传入 `--tcp` 不会自动建连；连接仍由 Lobby 页的输入命令发起。

### 2.2 单帧执行顺序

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

这个顺序保证网络事件在本帧输入前先进入权威客户端视图；shell page-switch 又在页面 `update()` 前完成，所以后续输入总由当前 `active_slot` 解释。Loopback command 可能同步产生 event，并在本帧第二次 pump 中被 reducer 消费；TCP command 通常只排入输出 buffer，响应在后续帧的 `poll()` 中到达。

### 2.3 F1–F9 槽位切换

当前实现使用数字 `1`–`9` 对应设计中的九个固定 F-page slot：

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

Help 页是 `ALWAYS`，其余现有槽位是 `LAZY_PERSISTENT`，所以首次访问时创建，离开后保留实例和 domain 外部状态。`RECREATE` 分支已由切换器支持，但当前没有槽位使用它。页面切换不会断开 TCP，也不会销毁 `OnlineContext` 中的 active room。

### 2.4 普通输入、command 与 render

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

Terminal adapter 会统一填充所有 input flag，但只有活动页会解释与自己相关的字段。例如 `C` 在 Local Canvas 表示 clear，在 Lobby 表示 connect；非活动页面不会收到 `update()`。页面只提交 typed command，所有状态写入集中在 dispatcher/reducer。在线 draw 不做 prediction，必须等 gateway 产生的权威 delta 后才更新 canvas。

| 输入 | Shell/活动页解释 |
|---|---|
| `1`–`9` | shell 切换固定 page slot |
| `Q` / `Esc` | shell 提交 quit |
| 方向键 / `WASD` | Local Canvas 或 Online Room 移动 cursor |
| `Space` / `Enter` | Local Canvas 本地写 cell，或 Online Room 提交 draw |
| `P` | Local Canvas 或 Online Room 切换 brush |
| `C` | Local Canvas clear；Lobby connect |
| `N` | Lobby create room |
| `R` / `T` / `G` | Online Room ready / start / demo guess |

## 3. 消息矩阵

| Client → Server | Server → Client | 语义 |
|---|---|---|
| `C_HELLO(display_name)` | `S_HELLO(connection_id, account_id)` | 完成协议握手，connection 从 `WAIT_HELLO` 进入 `READY` |
| `C_CREATE_ROOM(rules)` | `S_ROOM_SNAPSHOT` | 原子创建 room、加入创建者并返回初始完整视图 |
| `C_PLAYER_READY(room_id, ready)` | `S_ROOM_EVENT(READY_CHANGED)` | 房间内广播，增加 `room_seq` |
| `C_START_GAME(room_id)` | `S_ROOM_EVENT(ROUND_STARTED)` | Server 校验 owner/all-ready，清空画布并进入 drawing |
| `C_DRAW_OPERATION(room_id, op)` | `S_ROOM_EVENT(DRAW_APPLIED)` | Server 原子校验并应用 patch，然后广播 normalized operation |
| `C_SUBMIT_GUESS(room_id, text)` | `S_ROOM_EVENT` 或 `S_ERROR` | 正确猜测广播结果；无效身份/阶段/答案返回拒绝 |
| 任意非法请求 | `S_ERROR(code, authoritative_revision, message)` | 请求相关错误，不修改权威状态 |

目前 Server 端已经定义了 list/join message type，但本轮没有增加客户端房间列表/加入功能，因此 dispatcher 暂不开放这两个操作。

## 4. TCP 建连与 HELLO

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

TCP connect 成功不等于协议可用；只有收到有效 `S_HELLO` 后 gateway 才进入 `READY`。在此之前的 create/draw 等调用会在客户端侧生成拒绝事件。

如果 socket EOF、poll error 或 payload decode 失败，gateway 关闭 socket并产生 `ONLINE_DISCONNECTED(generation=N)`。Reducer 用 generation 防止旧连接事件覆盖新连接状态。

## 5. 创建房间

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

创建与加入创建者是一个 Server 事务语义。Client 不需要再发送一次 join；如果 snapshot 编码或 room 创建失败，connection 不应暴露半初始化客户端状态。

## 6. Ready 与 Start：响应也是广播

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

同一个 `S_ROOM_EVENT` 对发起者既是状态确认，也是房间广播。Server 给发起者保留原 `request_id`，给其他参与者使用 `request_id=0`。所有参与者看到相同 `room_seq`。

## 7. Draw 成功路径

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

当前 TCP 版本不做客户端 prediction，因此发送后要等 Server delta 才显示该 patch。未来 prediction 只能写 display canvas；authoritative canvas 仍只由 Server event 更新。

## 8. Draw/请求拒绝路径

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

拒绝不是 room broadcast，不增加 `room_seq`，也不修改 canvas。常见拒绝包括：connection 绑定不匹配、非画者绘图、phase 不允许、revision 过期、patch 越界、glyph 不在 ruleset。

## 9. Room sequence 处理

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

Reducer 已实现 duplicate/contiguous/gap 判定；`C_RESUME_ROOM` 和 Server event ring 尚未实现，所以当前 gap 只会标记 `needs_snapshot`。

## 10. TCP 分片与粘包

TCP 是 byte stream，不保留 message 边界。两端采用相同循环：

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

因此一个 frame 可以跨多次 `recv()`，一次 `recv()` 也可以包含多个 frame。Decoder 必须恰好消费 payload；尾随字节、截断字符串和非法 count 都会被拒绝。

## 11. 断开连接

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

页面切换不会触发该流程；只有 socket 断开或未来明确的 `LEAVE_ROOM` command 才改变 participant connection state。

## 12. Server tick 内的顺序

一个 `poll()` tick 可以同时看到多个 connection ready。Server 按 connection slot 顺序处理，每个连接内按 frame 到达顺序处理；每个 frame 在下一个 frame 之前完成 room event 应用和 effect 入队。因此同一房间永远只有一个确定的事件全序。

输出队列也是非阻塞的：`send()` 遇到 `EAGAIN` 保留未发送 bytes，下一次 `POLLOUT` 继续。队列达到硬上限时连接会失败，而不是无限增长内存。
