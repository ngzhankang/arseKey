# draw_guess_server

A single-threaded, non-blocking TCP server prototype. One `poll()` event loop owns the listener, all connections, the output queues, the `DgRoomManager`, and all authoritative `DgRoom` state.

```sh
make -C apps/draw_guess_server
make -C apps/draw_guess_server check
./build/apps/draw_guess_server/draw_guess_server --bind 127.0.0.1 --port 7777
```

What the server currently implements:

- Non-blocking accept/read/write with fragmentation/coalescing framing.
- `C_HELLO -> S_HELLO` connection handshake and a temporary in-memory identity.
- Dispatch of create-room, ready, start, draw, and guess requests.
- Hard caps of 32 connections and 32 in-memory rooms.
- Room-binding validation, authoritative room event/effect handling, and in-room broadcast.
- `request_id` request correlation, `room_seq` broadcast ordering, and canvas-revision validation.
- Disconnects converted into `PLAYER_LEAVE`; a room is reclaimed after its last connection leaves.

Not yet implemented: TLS, login/sessions, room list/join UI, a rate limiter, timers, and a SQLite worker. The account ID is currently stood in by the connection ID and is not production-ready.
