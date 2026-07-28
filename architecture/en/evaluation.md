# Architecture Implementation Review

[中文](../zh/evaluation.md)

## 1. Conclusion

After adding real TCP, the original “page/Context → gateway port → authoritative room event/effect” boundary still holds. Pages did not need to manage sockets, and `DgRoom` did not need to understand connections. This supports continuing with the overall architecture.

The second implementation round also validated the extraction timing. Canvas, protocol, and room core moved out of the app into `draw_canvas`, `draw_protocol`, and `draw_room` only after the client and independent server became two real consumers. This avoided freezing a public API too early in the first round.

## 2. Implemented and verified

| Scope | Verification |
|---|---|
| `draw_canvas` unit test | Atomic patches, revision, and no partial mutation on an out-of-bounds failure |
| `draw_protocol` unit test | Frame fragmentation, explicit byte order, and create/draw/snapshot/delta round trips |
| `draw_room` unit test | Join, ready, owner start, draw, and effects |
| Client loopback self-test | Page switching, offline canvas, snapshot/delta, and sequence gaps |
| Server self-test | Room-manager creation, IDs/binding, snapshot, and capacity state |
| Real TCP integration | Complete cross-process `HELLO → CREATE → READY → START → DRAW` path |
| Repository-wide tests | Existing `sifmt`, `tui`, and `tuiui` tests pass together with the new library tests |

The end-to-end test uses a separate server process and a headless client runner. It covers nonblocking connect, bidirectional framing, payload codecs, dispatcher, room manager, room effects, server output queue, TCP gateway, and client reducer.

## 3. Design corrections driven by implementation

- The client gateway gained `poll()` so asynchronous connect, read, write, and broadcasts enter the per-frame event queue. Business APIs do not return fake synchronous results.
- `DgServerApp` is large, so the composition root now owns it on the heap; connection buffers retain explicit fixed limits.
- A server connection stores a `(room_id, participant_id)` binding and does not trust only the room ID in the payload.
- `S_ERROR` carries the authoritative canvas revision. A mismatch makes the client set `needs_snapshot`.
- Participant disconnect is encoded as a room delta. The room manager reclaims an empty room after its last connection leaves, preventing fixed room-slot leaks.
- Wire string decoders reject truncated, oversized, and embedded-NUL strings. The server separately rejects control characters to prevent terminal text injection.

## 4. Current limitations

| Limitation | Impact | Next step |
|---|---|---|
| Plaintext IPv4 TCP | Unsuitable for untrusted networks; no DNS/IPv6 yet | TLS adapter and endpoint parser |
| Temporary connection identity | No real account, session, or permission restoration | Auth/Session module inside the server |
| No room list/join client flow | The current TCP happy path has each connection create its own room | Lobby directory and join protocol handler |
| No resume/event ring | A sequence gap can only set `needs_snapshot` | `C_RESUME_ROOM` plus missing events or snapshot |
| No heartbeat/idle/rate limit | Insufficient control of slow connections and hostile requests | Timer, token bucket, and per-IP quota |
| No round timer/next round | State machine covers only initial start, drawing, guessing, and result | Event-loop timer source |
| No worker/repository | No password hashing, SQLite, or match history | Bounded job queue and completion path |
| Contiguous buffers use `memmove` | Many small frames incur copy cost | Change to a ring buffer only after profiling |
| Fixed output queue | A slow consumer is disconnected on capacity failure | Explicit backpressure and slow-client policy |
| No client prediction | Drawing feedback is slower over a WAN | Dual-canvas prediction and reconciliation |

## 5. Concurrency and resource evaluation

One event loop is appropriate for the current limit of 32 connections and 32 rooms:

- room events are naturally serial, with no lock order or cross-thread object-lifetime problem;
- nonblocking reads and writes prevent one client from pausing the server;
- fixed buffers and payload/canvas/patch limits prevent unbounded memory growth;
- large or blocking tasks have not been added, so the event loop has no hidden worker dependency.

If profiling proves that one CPU thread is the bottleneck, first shard rooms across several event-loop shards instead of allowing several threads to write one `DgRoom`. Each room should still have exactly one owner.

## 6. Risks

| Risk | Likelihood/impact | Mitigation |
|---|---|---|
| Decoder memory-safety defect | Medium/high | ASan/UBSan, per-payload unit tests, framing/payload fuzzing |
| Slow client exhausts output queue | Medium/medium | Bounded queue, write timeout, disconnect policy, and metrics |
| Hostile rules consume resources | High/high | Server canvas-cell limit, glyph/text validation, and rules schema |
| Reconnect lets stale events contaminate state | Medium/high | Connection generation, `room_seq`, and session binding |
| Blocking job enters the event loop | Medium/high | Repository/Auth return only future/completion objects and never call blocking APIs inline |
| Auth is split into a service too early | Medium/high | Modularize in-process first and require trust-domain or scaling evidence before splitting |

## 7. Acceptance gates for continuing with this architecture

Before entering the persistence phase:

1. Let two real clients join one room and verify broadcast `request_id=0` plus identical `room_seq` values.
2. Resume after disconnect using a session plus `last_room_seq`, atomically replacing the snapshot when retained events are insufficient.
3. Put framing, every payload decoder, and the ruleset validator under fuzz/ASan CI.
4. Define testable heartbeat, rate-limit, output-backpressure, and idle-cleanup policies.
5. Prove under load that Auth/SQLite jobs do not delay room timers.

If future features force pages to retain requests/sockets, workers to retain `DgRoom *`, or network handlers to mutate state without a room event, treat that as an architecture regression and stop extending it.
