# draw_guess_server

单线程、非阻塞 TCP 服务器原型。一个 `poll()` 事件循环拥有 listener、所有 connection、输出队列、`DgRoomManager` 和全部权威 `DgRoom` 状态。

```sh
make -C apps/draw_guess_server
make -C apps/draw_guess_server check
./build/apps/draw_guess_server/draw_guess_server --bind 127.0.0.1 --port 7777
```

当前服务器实现：

- 非阻塞 accept/read/write 和分片/粘包 framing。
- `C_HELLO -> S_HELLO` 连接握手和临时内存身份。
- 创建房间、ready、start、draw、guess 请求分派。
- 最多 32 个连接和 32 个内存房间的硬上限。
- room binding 校验、权威房间 event/effect、房间内广播。
- `request_id` 请求关联、`room_seq` 广播排序和 canvas revision 校验。
- 连接断开转换成 `PLAYER_LEAVE`，最后一名连接离开后回收房间。

尚未实现 TLS、登录/会话、房间列表/加入 UI、rate limiter、计时器和 SQLite worker。当前 account ID 由 connection ID 临时代替，不能用于生产环境。
