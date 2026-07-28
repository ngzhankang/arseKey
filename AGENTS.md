# arseKey

## Project Overview
arseKey is the 50.003 Elements of Software Construction Course for the 50.005 x 50.003 Corestack Challenge. arseKey is written in C Language. We seek to follow Linux/FreeBSD standard practices and prioritize quality over speed.

## Project Structure
```md
Makefile, config.mk, mk/   # Build system (GNU Make). mk/lib.mk + mk/app.mk are included per component
include/tg/                # Shared base layer (base.h, compiler.h, result.h, types.h); every lib/app compiles with -I include
libs/                      # draw_canvas, draw_protocol, draw_room, sifmt, template, tui, tuiui
apps/                      # draw_guess (client), draw_guess_server, template (skeleton)
architecture/ , architecture/en/   # Design docs (originals + English mirror under en/)
backlog/                   # Backlog tooling (see below)
database/                  # Empty placeholder
build/                     # Generated output (git-ignored)
```
This is a small C project workspace holding several experimental C libraries plus one or more standalone applications/games built on top of them. The build system uses only Makefiles, with all generated output placed under `build/`.


## What this repo is

This is the working repo for **arseKey** (a.k.a. CoreStack ESC), a SUTD Term 5 group project. It holds the C libraries (`libs/`), the applications built on them (`apps/` — the draw-and-guess client and server), the shared base layer (`include/tg/`), the Make-based build system, design docs (`architecture/`), and the backlog tooling (`backlog/`). `database/` is an empty placeholder.

## Build

GNU Make only. The top-level `Makefile` auto-discovers `libs/*/Makefile` and `apps/*/Makefile` (skipping the `template/` dirs) and drives everything through `mk/lib.mk` / `mk/app.mk`.

```sh
make              # build all libs and apps -> build/
make libs         # libraries only -> build/libs/lib<name>.a
make apps         # apps only -> build/apps/<app>/<app>
make test         # build and run each lib's tests
make debug        # same as `all` with BUILD_PROFILE=debug -> build/debug/
make clean
```

Per-component builds work too, e.g. `make -C apps/draw_guess` or `make -C apps/draw_guess check` (the app's self-test). App smoke tests: `./build/apps/draw_guess/draw_guess --self-test` and the server's `--self-test`.

> **Path caveat:** GNU Make cannot handle spaces in `$(CURDIR)`, and this repo's absolute path currently contains spaces, so `make` fails in place. Build from a space-free path (relocate or clone the repo somewhere without spaces) until the checkout location is fixed.

### Docker / GHCR

A root `Dockerfile` provides a Debian image with the GNU C toolchain (`gcc`, `make`, `gdb`, `valgrind`). Building in the container also sidesteps the path caveat above, since the source is mounted to the space-free `/workspace`:

```sh
docker build -t arsekey-dev .
docker run --rm -it -v "$(pwd)":/workspace arsekey-dev   # then `make` inside
```

`.github/workflows/docker.yml` builds a multi-arch (`linux/amd64` + `linux/arm64`) image and pushes it to GHCR as `ghcr.io/ngzhankang/arsekey` on pushes to `main`, `v*` tags, or manual dispatch, authenticating with the built-in `GITHUB_TOKEN` (no PAT/secrets). See the README for tags and pull instructions.

## Backlog tooling

The backlog tooling lives in `backlog/`. `backlog/populate-board.py` reads `backlog/corestack-backlog.csv` and, for each row, creates a labelled GitHub Issue and adds it to a GitHub Project. The GitHub Project board is the live source of truth; the CSV is a snapshot that seeded it and doubles as a regeneration seed.

Prerequisites (the `project` scope is separate from normal auth and easy to miss):
```
gh auth login
gh auth refresh -s project
```

Run:
```
./backlog/populate-board.py <owner/repo> <project-number>      # e.g. ./backlog/populate-board.py ngzhankang/arseKey 3
./backlog/populate-board.py ngzhankang/arseKey 3 --dry-run     # prints gh commands, creates nothing
./backlog/populate-board.py ngzhankang/arseKey 3 --skip-labels # don't (re)create labels
```

Key behaviours to preserve when editing:
- **Resumable / idempotent.** Each created issue's title→URL is recorded in `backlog/.created.json`; titles already present are skipped, so a mid-run failure never produces duplicates. Keep `.created.json` under version control — it is the run state, not a throwaway cache. Titles are the dedupe key, so changing a CSV `Title` after a run creates a *new* issue rather than updating the old one.
- **CSV is the source of truth.** Columns: `Title, Body, Epic, Owner, Status, Priority, Size, Labels`. `Labels` is a comma-separated list per row; every label used there must exist in the `LABELS` dict in `populate-board.py` (label creation is driven by that dict, not by the CSV). The Epic/Owner/Priority/Size fields are appended into the issue body as a markdown footer; Status is not applied by the script — board fields are set manually in the Project UI afterward.
- On any `gh` failure the loop **breaks** (not continues) so state stays consistent for a clean resume.

## Working conventions

- The board maps to the coursework structure: epics for the shared **CoreStack** networking/persistence/crypto/logging layer, per-use-case issues (`UC1`–`UC11`), the Tetris port that reuses CoreStack, and deliverable/docs/process issues. Keep new backlog items consistent with that scheme.
- Commit attribution matters for grading (see backlog issue "Ensure Git commit attribution is clean per member") — be careful with author identity on commits.
