# 架构实现复盘

[English](../en/evaluation.md)

## 1. 结论

在加入真实 TCP 后，原有“页面/Context → gateway port → 权威房间 event/effect”边界仍然成立，没有要求页面管理 socket，也没有要求 `DgRoom` 了解连接。这说明总体架构适合继续演进。

第二轮实现还验证了一个提取时机：当客户端和独立服务器成为两个真实消费者后，画布、协议和房间核心才从 app 内提取为 `draw_canvas`、`draw_protocol`、`draw_room`，避免了第一轮过早固定公共 API。

## 2. 已实现并验证

| 范围 | 验证内容 |
|---|---|
| `draw_canvas` unit test | 原子 patch、revision、越界失败不产生半更新 |
| `draw_protocol` unit test | frame 分片、显式字节序、create/draw/snapshot/delta round-trip |
| `draw_room` unit test | join、ready、owner start、draw、effect |
| Client loopback self-test | 页面切换、离线画布、snapshot/delta、序号缺口 |
| Server self-test | room manager 创建、ID/binding、snapshot 和容量状态 |
| 真实 TCP integration | `HELLO → CREATE → READY → START → DRAW` 完整跨进程路径 |
| 全仓测试 | 原有 `sifmt`、`tui`、`tuiui` 测试与新增库测试共同通过 |

端到端测试使用独立 server process 和无 TUI client runner，覆盖非阻塞 connect、双向 framing、payload codec、dispatcher、room manager、room effect、server output queue、TCP gateway 和 client reducer。

## 3. 实现反馈带来的设计修正

- Client gateway 增加 `poll()`，让异步 connect、读、写与广播进入每帧事件队列；业务 API 没有返回“假同步结果”。
- `DgServerApp` 较大，composition root 改为 heap 持有；connection buffer 保持显式固定上限。
- Server connection 保存 `(room_id, participant_id)` binding，不能仅相信 payload 中的 room ID。
- `S_ERROR` 携带 authoritative canvas revision；Client 检测不一致后标记 `needs_snapshot`。
- participant disconnect 被编码成 room delta；最后一个连接离开后 room manager 回收空房间，避免固定 room slot 泄漏。
- Wire string decoder 拒绝截断、超长和内嵌 NUL；Server 另外拒绝控制字符，防止终端文本注入。

## 4. 当前限制

| 限制 | 影响 | 下一步 |
|---|---|---|
| 明文 IPv4 TCP | 不适合非可信网络，暂不支持 DNS/IPv6 | TLS adapter、endpoint parser |
| 临时 connection identity | 没有真实账户、session 或权限恢复 | Server 内 Auth/Session module |
| 无 room list/join 客户端流程 | TCP 主流程目前是每个连接创建自己的 room | Lobby directory + join protocol handler |
| 无 resume/event ring | seq gap 只能标记 `needs_snapshot` | `C_RESUME_ROOM` + missing events/snapshot |
| 无 heartbeat/idle/rate limit | 慢连接和恶意请求的控制不足 | timer、token bucket、per-IP quota |
| 无 round timer/next round | 状态机只覆盖基本开局、绘图、猜测/结果 | event-loop timer source |
| 无 worker/repository | 没有密码哈希、SQLite 和历史记录 | bounded job queue + completion |
| 连续 buffer 使用 `memmove` | 大量小 frame 时有复制成本 | profiling 后改 ring buffer |
| 固定 output queue | 慢消费者会被容量错误断开 | 明确 backpressure/slow-client policy |
| 无客户端 prediction | WAN 延迟下绘制反馈较慢 | 双画布 prediction/reconciliation |

## 5. 并发与资源评估

单事件循环适合当前 32 connections / 32 rooms 的上限：

- room event 天然串行，没有锁顺序和跨线程对象生命周期问题；
- nonblocking read/write 不因单个客户端停顿；
- 固定 buffer 和 payload/canvas/patch 上限阻止无界内存增长；
- 大型或阻塞任务尚未加入，因此 event loop 没有隐藏的 worker 依赖。

当 profiling 证明单线程 CPU 成为瓶颈时，优先按 room 分片到多个 event-loop shard，而不是让多个线程同时写一个 `DgRoom`。每个 room 仍应只有一个 owner。

## 6. 风险

| 风险 | 概率/影响 | 缓解 |
|---|---|---|
| Decoder 内存安全问题 | 中/高 | ASan/UBSan、每类 payload 单测、framing/payload fuzz |
| 慢客户端耗尽 output queue | 中/中 | 有界队列、写超时、断开策略和指标 |
| 恶意规则导致资源消耗 | 高/高 | Server canvas cell 上限、glyph/text validation、规则 schema |
| 断线重连造成旧事件污染 | 中/高 | connection generation、room_seq、session binding |
| 阻塞 job 进入 event loop | 中/高 | Repository/Auth 只能返回 future/completion，不直接调用阻塞 API |
| Auth 过早拆服务 | 中/高 | 先同进程模块化，以信任域/扩容证据作为拆分门槛 |

## 7. 继续采用该架构的验收门槛

进入持久化阶段前应完成：

1. 两个真实客户端加入同一房间，并验证广播 `request_id=0` 和一致 `room_seq`。
2. 断线后用 session + `last_room_seq` 恢复，事件不足时原子替换 snapshot。
3. framing、所有 payload decoder 和 ruleset validator 进入 fuzz/ASan CI。
4. heartbeat、rate limit、output backpressure 和 idle cleanup 有可测试策略。
5. Auth/SQLite job 在压力测试中不拖延 room timer。

如果后续功能迫使页面直接保存 request/socket、worker 持有 `DgRoom *`，或 network handler 绕过 room event 直接改状态，应视为架构回归并停止扩展。
