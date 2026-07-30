# arseKey

Project instructions — layout, build targets, backlog tooling, conventions —
live in [AGENTS.md](AGENTS.md), the tool-agnostic file every coding agent on
this repo reads. `CLAUDE.md` is a stub that imports it; Claude-Code-specific
config (the C review subagent, `/build` `/test` `/self-test` commands, C style
and git-hygiene rules, permissions) lives in `.claude/` and is documented in
AGENTS.md.

## Building in Docker

The repo ships a `Dockerfile` (Debian + GNU C toolchain: `gcc`, `make`, `gdb`,
`valgrind`, `git`) so you can build on a consistent Linux environment. Building
inside the container also sidesteps the path-with-spaces caveat (noted below)
that breaks `make` in place, because the source is mounted to `/workspace`.

Build the image once:

```sh
docker build -t arsekey-dev .
```

Then run it with the repo mounted, and build as usual inside:

```sh
docker run --rm -it -v "$(pwd)":/workspace arsekey-dev
# inside the container:
make          # -> build/
make test
```

One-shot build without the interactive shell:

```sh
docker run --rm -v "$(pwd)":/workspace arsekey-dev make
```

> On Apple Silicon the image runs as `arm64` by default. Add
> `--platform=linux/amd64` to `docker build`/`docker run` to match an x86_64
> Linux target (slower, via emulation).

> **Path caveat:** GNU Make cannot handle spaces in `$(CURDIR)`, and this
> repo's absolute path currently contains spaces, so a bare `make` fails in
> place. Build inside the container (which mounts to the space-free
> `/workspace`) or from a relocated, space-free checkout.

## Running the games

Building (above) produces two binaries:

- `build/apps/draw_guess_server/draw_guess_server` — the multiplayer server
- `build/apps/draw_guess/draw_guess` — the TUI client (`draw_guess`, a
  Gartic-Phone-style ASCII drawing game)

These need a real terminal (TTY) to run. Since the build output already lands
on your host filesystem via the volume mount, running them directly there is
simplest — you don't need to re-enter the `arsekey-dev` container (though
`docker run -it` would work too, if you'd rather stay containerized).

### Single player (loopback, no server needed)

```sh
./build/apps/draw_guess/draw_guess
```

With no arguments, the client talks to an in-process loopback gateway instead
of a real socket — useful for trying the UI without standing up a server.

### Multiplayer

Start the server first:

```sh
./build/apps/draw_guess_server/draw_guess_server --bind 0.0.0.0 --port 7777
```

`--bind`/`--port` default to `127.0.0.1:7777` if omitted. Leave this running,
then connect one client per player (in separate terminals, or separate
machines pointed at the server's real IP):

```sh
./build/apps/draw_guess/draw_guess --tcp <server-ip> <port>
```

Stop the server with `Ctrl-C` (`SIGINT`/`SIGTERM` are handled for a clean
shutdown).

### Client controls

The client is a paged TUI; press `1`–`9` to switch pages (or `q`/`Esc` to
quit from any page):

| Page | Name |
|---|---|
| 1 | Help |
| 2 | Documents |
| 3 | Local Canvas (offline scratch canvas) |
| 4 | Rules & Prompts |
| 5 | Local Profile |
| 6 | PTY |
| 7 | Online Lobby |
| 8 | Online Room |
| 9 | Settings |

**Local Canvas (page 3):** `WASD`/arrows move the cursor, `Space`/`Enter`
draws, `P` cycles brush, `C` clears.

**Online Lobby (page 7):**

| Key | Action |
|---|---|
| `C` | Connect to the server |
| `N` | Create a new room |
| `L` | Refresh the public room list |
| `W`/`S` | Move the selection in the room list |
| `J` | Join the selected room |

**Online Room (page 8):** once connected and in a room —

| Key | Action |
|---|---|
| `WASD`/arrows | Move the canvas cursor |
| `Space`/`Enter` | Draw |
| `P` | Cycle brush |
| `T` | Start the game (host only) |
| `G` | Submit a demo guess |
| `X` | Leave the room |
| `V` | Toggle pending room visibility (public/private) |
| `=` / `-` | Adjust pending max-player count |
| `F` | Apply the pending config (host only) |
| `,` / `.` | Cycle the kick target |
| `K` | Kick the selected target (host only) |
| `E` | End the game, returning to the waiting lobby (host only) |

### Self-tests

Each binary has a built-in smoke test that doesn't need the other running:

```sh
./build/apps/draw_guess/draw_guess --self-test
./build/apps/draw_guess_server/draw_guess_server --self-test
```

There's also a live two-client integration check that drives a real client
against a real server over TCP (start the server first, then in another
terminal):

```sh
./build/apps/draw_guess_server/draw_guess_server --bind 127.0.0.1 --port 7777 &
./build/apps/draw_guess/draw_guess --tcp-self-test 127.0.0.1 7777
```

## Container image (GHCR)

The `.github/workflows/docker.yml` workflow builds a **multi-arch**
(`linux/amd64` + `linux/arm64`) image and publishes it to the GitHub Container
Registry on every push to `main`, on `v*` tags, or via manual dispatch. It uses
the built-in `GITHUB_TOKEN` — no personal access token or secrets to configure.

Image: `ghcr.io/ngzhankang/arsekey` (GHCR names are always lowercase).

Tags produced:

- `main` — latest build of the default branch
- `sha-<short>` — the exact commit
- `<version>` — semver, only when a `v*` tag is pushed (e.g. `v0.1.0` → `0.1.0`)

Pull it:

```sh
docker pull ghcr.io/ngzhankang/arsekey:main
```

New packages default to **private**. To make it public and link it to the
repo, use the package's *Package settings* page under
`github.com/users/ngzhankang/packages`.
