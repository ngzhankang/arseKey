# draw_guess 架构原型

这是根据 `architecture/zh/memo.md`、`architecture/en/game_spec.md` 和 `architecture/arch_rough_sketch.png` 实现的首轮纵向切片。它不是完整游戏，而是用可运行代码验证以下边界：

- 客户端 Shell 持有固定的九个持久页面槽，页面只提交命令。
- 离线画布和在线房间分别由不同 Context 持有。
- 在线事件先更新 Context，再通知页面刷新。
- 客户端依赖 `DgOnlineGateway` 端口，不依赖 socket 或具体网络实现。
- 服务端房间只消费 event、修改权威状态并产生 effect，不直接渲染、发包或写库。
- 共享画布操作和协议头不依赖客户端、服务端或 TUI。

客户端支持两种 composition：默认 loopback gateway 便于离线开发；`--tcp IPv4 PORT` 使用非阻塞 TCP gateway 连接独立 `draw_guess_server`。两种 adapter 实现同一个端口，页面和 Context 不感知差异。

## 构建与运行

```sh
make -C apps/draw_guess
make -C apps/draw_guess check
make -C apps/draw_guess debug
make -C apps/draw_guess debug-run
make -C apps/draw_guess_server
```

无参数运行交互式 TUI：

```sh
./build/apps/draw_guess/draw_guess
```

真实 TCP 模式分别在两个终端运行：

```sh
./build/apps/draw_guess_server/draw_guess_server --bind 127.0.0.1 --port 7777
./build/apps/draw_guess/draw_guess --tcp 127.0.0.1 7777
```

进入客户端第 7 页后按 `C` 才开始非阻塞连接，连接成功后按 `N` 创建房间。

不需要终端的架构自测：

```sh
./build/apps/draw_guess/draw_guess --self-test
```

服务器已运行时可执行无 TUI 的真实 TCP 纵向检查：

```sh
./build/apps/draw_guess/draw_guess --tcp-self-test 127.0.0.1 7777
```

## 交互键

| 键 | 行为 |
|---|---|
| `1`–`9` | 切换固定页面槽 |
| 方向键或 `WASD` | 移动画布光标 |
| `Space` / `Enter` | 绘制 |
| `P` | 切换笔刷字符 |
| `C` | 本地页清空画布；大厅页连接 gateway |
| `N` | 大厅页创建房间 |
| `R` | 房间页切换 ready |
| `T` | 房间页开始游戏 |
| `G` | 提交演示猜测；当前单玩家是画者，因此会展示服务端拒绝路径 |
| `Q` / `Esc` | 退出 |

设计中的 F1–F9 路由目前映射为数字键；vendored 的 `third_party/corestack` `tui` 库现已暴露功能键事件（`TUI_KEY_F1`–`TUI_KEY_F12`），但 client 的 terminal input adapter 尚未切换为消费这些事件。这个差异只存在于 terminal input adapter，不影响页面槽接口。

## 代码布局

```text
src/
├── main.c                 # composition root
├── client/                # Shell、页面、Context、命令/事件、gateway port、surface
├── adapters/              # TUI、loopback gateway 和 TCP gateway
└── testing/               # 无终端架构检查
```

跨进程契约和权威房间核心已经提取到 `libs/draw_canvas`、`libs/draw_protocol` 与 `libs/draw_room`，由客户端和独立服务器共同消费。

完整架构说明从 [`../../architecture/zh/README.md`](../../architecture/zh/README.md) 开始。
