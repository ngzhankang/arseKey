# ASCII Draw-and-Guess 架构

[English](../en/README.md)

## 1. 当前结论

系统采用“独立客户端 + 模块化单体服务器 + 共享纯逻辑库”。网络边界已经由真实非阻塞 TCP 实现；认证、Lobby、Room 和持久化仍应先保持服务器内部模块，不继续拆成微服务。

```mermaid
flowchart LR
    subgraph ClientProcess[draw_guess client process]
        Input[Terminal input] --> Shell[Client Shell]
        Shell --> Pages[Persistent page slots]
        Pages --> Commands[Command queue]
        Commands --> Contexts[Offline / Online Context]
        Contexts --> Port[DgOnlineGateway port]
        Contexts --> Surfaces[Page + Chrome surfaces]
        Surfaces --> Terminal[Terminal adapter]
    end

    subgraph ServerProcess[draw_guess_server process]
        Listener[TCP listener] --> EventLoop[poll event loop]
        EventLoop --> Connections[Connection framing + output queues]
        Connections --> Dispatcher[Protocol dispatcher]
        Dispatcher --> Manager[DgRoomManager]
        Manager --> Rooms[Authoritative DgRoom runtimes]
        Rooms --> Effects[Room effects]
        Effects --> Connections
    end

    Port --> TcpAdapter[TCP gateway adapter]
    TcpAdapter <-->|framed TCP| Listener

    CanvasLib[draw_canvas] --> Contexts
    CanvasLib --> Rooms
    ProtocolLib[draw_protocol] --> TcpAdapter
    ProtocolLib --> Dispatcher
    RoomLib[draw_room] --> Manager
```

默认客户端仍可选择 loopback adapter，用于不启动服务器的快速回归；`--tcp IPv4 PORT` 只改变 composition root，不改变页面、命令或 reducer。

## 2. 进程与模块边界

| 边界 | 当前实现 | 所有权 |
|---|---|---|
| 客户端 UI | `apps/draw_guess/client` | UI thread 持有页面、Offline/Online Context 和 surfaces |
| 客户端传输端口 | `DgOnlineGateway` | 客户端应用只调用 typed operation 和 `poll()` |
| TCP client adapter | `adapters/tcp_gateway` | 持有 socket、输入/输出 buffer、framing phase |
| Server event loop | `apps/draw_guess_server/server_app` | 唯一持有 listener、connections、room manager 和所有 room |
| Room manager | `server/room_manager` | 分配 room ID、创建/查找/回收 room、维护 directory revision |
| Room runtime | `libs/draw_room` | 串行消费 event，更新权威状态并产生 effect |
| Wire contract | `libs/draw_protocol` | DTO、20 字节 header、payload codec、上限与字节序 |
| Canvas contract | `libs/draw_canvas` | cell、原子 patch 和 canvas revision |

服务器当前没有 worker thread，因此所有 socket 和房间状态都由同一个事件循环串行处理。未来密码哈希和 SQLite 等阻塞工作只能提交复制了输入的 job；worker completion 必须通过 ID/generation 回到事件循环，不能持有 connection 或 room 裸指针。

## 3. 为什么仍是模块化单体服务器

真实 TCP 并不意味着需要把 Auth、Lobby 和 Room 拆成多个服务。P0/P1 的主要风险仍是：

- 协议字段和资源上限是否完整；
- 房间事件是否严格串行；
- `request_id`、`room_seq`、canvas revision 是否各司其职；
- 断线与恢复是否不会破坏权威状态；
- 阻塞存储是否与事件循环隔离。

独立 Auth Server 会新增跨服务超时、密钥分发和失败补偿。当前更合适的做法是在同一服务器进程中先建立 Auth/Repository port；只有出现独立信任域、独立扩缩容或密钥隔离需求后再拆进程。

## 4. 已固定的架构决策

| 决策 | 约束 |
|---|---|
| 页面只提交 command | 页面不得直接读写 socket、协议 buffer 或 room runtime |
| Online reducer 先更新 Context | 页面只能在 reducer 完成后收到刷新事件 |
| Gateway 由 composition root 注入 | loopback/TCP adapter 可互换，客户端核心不 include adapter |
| TCP 两端都使用显式 codec | 不发送 C struct；整数为大端，字符串为 `u16 length + bytes` |
| Server connection 绑定一个 participant/room | room request 的 room ID 必须与 connection binding 一致 |
| Room event 串行 | `DgRoom` 不加锁，不允许 worker 直接修改 |
| Room effect 解释在 server app | `DgRoom` 不发 socket、不写数据库 |
| 画布 patch 原子提交 | 校验 revision、数量、边界、glyph 后一次性更新 |
| 有界资源 | 连接、房间、payload、canvas cell、patch 和队列都有硬上限 |

## 5. 当前部署与运行

```sh
make

# terminal A
./build/apps/draw_guess_server/draw_guess_server --bind 127.0.0.1 --port 7777

# terminal B
./build/apps/draw_guess/draw_guess --tcp 127.0.0.1 7777
```

当前只实现明文 TCP，部署到非可信网络前必须增加 TLS adapter 或在可信 TLS terminator 后运行。当前 account ID 也是 connection ID 派生的临时身份，不是认证结果。

## 6. 下一阶段

1. 实现 room list/join 和目录 delta，但不增加新的状态所有者。
2. 增加 `RESUME_ROOM(last_room_seq)`、近期事件 ring 和 snapshot fallback。
3. 加入连接速率限制、heartbeat、idle timeout 和每 IP 配额。
4. 在 server 内增加 Auth/Session module，再接 password-hash worker。
5. 增加 Repository port、SQLite adapter、migration 和 persistence completion。
6. 最后实现客户端 prediction display canvas、dirty region、Unicode/ruleset validator。

模块细节见 [modules.md](modules.md)，完整 client/server 时序见 [flows.md](flows.md)，验证与限制见 [evaluation.md](evaluation.md)。
