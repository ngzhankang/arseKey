# ASCII Draw-and-Guess Architecture

[中文](../zh/README.md)

## 1. Current conclusion

The system uses an independent client, a modular-monolith server, and shared pure-logic libraries. A real nonblocking TCP connection now forms the network boundary. Authentication, Lobby, Room, and persistence should remain internal server modules for now instead of being split into microservices.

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

The default client can still select the loopback adapter for quick regression tests without starting a server. `--tcp IPv4 PORT` changes only the composition root; it does not change pages, commands, or the reducer.

## 2. Process and module boundaries

| Boundary | Current implementation | Ownership |
|---|---|---|
| Client UI | `apps/draw_guess/client` | The UI thread owns pages, Offline/Online Context, and surfaces |
| Client transport port | `DgOnlineGateway` | The client app calls only typed operations and `poll()` |
| TCP client adapter | `adapters/tcp_gateway` | Owns the socket, input/output buffers, and framing phase |
| Server event loop | `apps/draw_guess_server/server_app` | Exclusively owns the listener, connections, room manager, and every room |
| Room manager | `server/room_manager` | Allocates room IDs, creates/finds/reclaims rooms, and maintains the directory revision |
| Room runtime | `libs/draw_room` | Serially consumes events, mutates authoritative state, and produces effects |
| Wire contract | `libs/draw_protocol` | DTOs, the 20-byte header, payload codecs, limits, and byte order |
| Canvas contract | `libs/draw_canvas` | Cells, atomic patches, and canvas revision |

The server currently has no worker thread, so one event loop serially owns all sockets and room state. Future blocking work such as password hashing or SQLite access may submit only jobs with copied input. Worker completions must return to the event loop through IDs and generations; workers must never retain raw connection or room pointers.

## 3. Why the server remains a modular monolith

Real TCP does not imply that Auth, Lobby, and Room need separate services. The main P0/P1 risks are still whether:

- protocol fields and resource limits are complete;
- room events remain strictly serial;
- `request_id`, `room_seq`, and canvas revision each have one clear purpose;
- disconnect and recovery preserve authoritative state;
- blocking storage is isolated from the event loop.

A separate Auth Server would add cross-service timeouts, key distribution, and failure compensation. It is more appropriate to establish Auth and Repository ports inside the same server process first. A process split should require evidence of a separate trust domain, independent scaling, or key-isolation requirements.

## 4. Fixed architecture decisions

| Decision | Constraint |
|---|---|
| Pages submit commands only | A page must not directly access sockets, protocol buffers, or a room runtime |
| Online reducer updates Context first | Pages receive refresh events only after reduction completes |
| The composition root injects the gateway | Loopback and TCP adapters are interchangeable; client core does not include adapter headers |
| Both TCP endpoints use explicit codecs | C structs are never sent; integers are big-endian and strings use `u16 length + bytes` |
| A server connection binds one participant and room | A request's room ID must match the connection binding |
| Room events are serial | `DgRoom` has no lock and workers may not mutate it |
| The server app interprets room effects | `DgRoom` neither sends socket data nor writes a database |
| Canvas patches commit atomically | Revision, count, bounds, and glyphs are all checked before mutation |
| Resources are bounded | Connections, rooms, payloads, canvas cells, patches, and queues all have hard limits |

## 5. Current deployment and execution

```sh
make

# terminal A
./build/apps/draw_guess_server/draw_guess_server --bind 127.0.0.1 --port 7777

# terminal B
./build/apps/draw_guess/draw_guess --tcp 127.0.0.1 7777
```

Only plaintext TCP is implemented. Before deployment on an untrusted network, add a TLS adapter or run behind a trusted TLS terminator. The current account ID is also a temporary identity derived from the connection ID, not an authentication result.

## 6. Next phase

1. Implement room list/join and directory deltas without introducing another state owner.
2. Add `RESUME_ROOM(last_room_seq)`, a recent-event ring, and snapshot fallback.
3. Add connection rate limiting, heartbeat, idle timeout, and per-IP quotas.
4. Add an Auth/Session module inside the server, followed by a password-hash worker.
5. Add a Repository port, SQLite adapter, migrations, and persistence completions.
6. Finally add a client prediction display canvas, dirty regions, and Unicode/ruleset validation.

See [modules.md](modules.md) for module details, [flows.md](flows.md) for complete client/server flows, and [evaluation.md](evaluation.md) for verification and limitations.
