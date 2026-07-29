# draw_guess architecture prototype

This is the first vertical slice implemented from `architecture/en/game_spec.md`, `architecture/en/memo.md`, and `architecture/arch_rough_sketch.png`. It is not a complete game; it is runnable code that validates the following boundaries:

- The client Shell owns a fixed set of nine persistent page slots; pages only submit commands.
- The offline canvas and the online room are held by separate Contexts.
- Online events update the Context first, then notify pages to refresh.
- The client depends on the `DgOnlineGateway` port, not on sockets or any concrete network implementation.
- A server-side room only consumes events, mutates authoritative state, and produces effects; it never renders, sends packets, or writes to a database directly.
- Shared canvas operations and the protocol header do not depend on the client, the server, or the TUI.

The client supports two compositions: the default loopback gateway for offline development, and `--tcp IPv4 PORT`, which uses a non-blocking TCP gateway to connect to a standalone `draw_guess_server`. Both adapters implement the same port, so pages and Contexts are unaware of the difference.

## Build and run

```sh
make -C apps/draw_guess
make -C apps/draw_guess check
make -C apps/draw_guess debug
make -C apps/draw_guess debug-run
make -C apps/draw_guess_server
```

Run the interactive TUI with no arguments:

```sh
./build/apps/draw_guess/draw_guess
```

For real TCP mode, run each side in its own terminal:

```sh
./build/apps/draw_guess_server/draw_guess_server --bind 127.0.0.1 --port 7777
./build/apps/draw_guess/draw_guess --tcp 127.0.0.1 7777
```

After entering the client's page 7, press `C` to begin the non-blocking connection; once connected, press `N` to create a room.

Architecture self-test that needs no terminal:

```sh
./build/apps/draw_guess/draw_guess --self-test
```

With the server already running, a headless real-TCP vertical check:

```sh
./build/apps/draw_guess/draw_guess --tcp-self-test 127.0.0.1 7777
```

## Key bindings

| Key | Action |
|---|---|
| `1`–`9` | Switch fixed page slot |
| Arrow keys or `WASD` | Move the canvas cursor |
| `Space` / `Enter` | Draw |
| `P` | Cycle brush character |
| `C` | Local page: clear canvas; lobby page: connect the gateway |
| `N` | Lobby page: create a room |
| `R` | Room page: toggle ready |
| `T` | Room page: start the game |
| `G` | Submit a demo guess; the single current player is the drawer, so this exercises the server's rejection path |
| `Q` / `Esc` | Quit |

The intended F1–F9 routing is currently mapped to the number keys; the vendored `third_party/corestack` `tui` lib now exposes function-key events (`TUI_KEY_F1`–`TUI_KEY_F12`), but the client's terminal input adapter has not yet been switched over to consume them. This difference lives only in the terminal input adapter and does not affect the page-slot interface.

## Code layout

```text
src/
├── main.c                 # composition root
├── client/                # Shell, pages, Contexts, commands/events, gateway port, surface
├── adapters/              # TUI, loopback gateway, and TCP gateway
└── testing/               # headless architecture checks
```

The cross-process contract and the authoritative room core have been extracted into `libs/draw_canvas`, `libs/draw_protocol`, and `libs/draw_room`, consumed by both the client and the standalone server.

The full architecture write-up starts at [`../../architecture/README.md`](../../architecture/README.md).
