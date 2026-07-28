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
