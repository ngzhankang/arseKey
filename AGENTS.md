# arseKey

## Project Overview
arseKey is the 50.003 Elements of Software Construction Course for the 50.005 x 50.003 Corestack Challenge. arseKey is written in C Language. We seek to follow Linux/FreeBSD standard practices and prioritize quality over speed.

## Project Structure
```md
Makefile, config.mk, mk/   # Build system (GNU Make). mk/lib.mk + mk/app.mk are included per component
include/tg/                # Shared base layer (base.h, compiler.h, result.h, types.h); every lib/app compiles with -I include
libs/                      # draw_canvas, draw_protocol, draw_room, sifmt, template
third_party/corestack/     # vendored submodule; draw_protocol links its wire lib, draw_guess links its tui lib
third_party/unity/         # vendored submodule (Unity test framework); libs opt in via LIB_USE_UNITY
apps/                      # draw_guess (client), draw_guess_server, template (skeleton)
architecture/                      # Design docs: use-cases/, diagrams/, en/ (English), zh/ (Chinese)
backlog/                   # Backlog tooling (see below)
.claude/                   # Claude Code config: agents/, commands/, rules/, settings.json (see below)
Dockerfile, .github/       # Toolchain container + CI that publishes it to GHCR
database/                  # Empty placeholder
build/                     # Generated output (git-ignored)
```
This is a small C project workspace holding several experimental C libraries plus one or more standalone applications/games built on top of them. The build system uses only Makefiles, with all generated output placed under `build/`.


## What this repo is

This is the working repo for **arseKey** (a.k.a. CoreStack ESC), a SUTD Term 5 group project. It holds the C libraries (`libs/`), the applications built on them (`apps/` — the draw-and-guess client and server), the shared base layer (`include/tg/`), the Make-based build system, design docs (`architecture/`), the backlog tooling (`backlog/`), and the agent tooling (`.claude/`). `database/` is an empty placeholder.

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

## Agent tooling (`.claude/`)

This file is the tool-agnostic instruction set; `CLAUDE.md` is a stub that
imports it so Claude Code picks it up. Everything Claude-Code-specific lives in
`.claude/`:

- **`rules/c-conventions.md`** — the authoritative C style guide (formatting,
  `Tg`/`Dg`-prefixed naming, `TgResult` error handling, types/literals,
  portability). Scoped to `**/*.c` and `**/*.h`, so it loads only when C files
  are in play. Put C style guidance here, not in this file.
- **`rules/git-hygiene.md`** — commit attribution is graded per member, so never
  change author identity or add co-authors unasked; commit/push only when asked;
  branch off `main` rather than committing to it.
- **`agents/c-reviewer.md`** — a review subagent for changes under `libs/` or
  `apps/`. It loads `c-conventions.md` itself (subagents don't inherit session
  rules), reviews the working diff for memory safety → error handling →
  conventions → portability → test coverage, verifies by running `make test` in
  the container, and reports Blocking / Should-fix / Nit without editing code.
- **`commands/`** — slash commands that run the build in the toolchain container,
  since the host path has spaces (see the caveat above): `/build`
  (`make`), `/test` (`make test`), `/self-test` (both apps' `--self-test`). Each
  builds the image first if it's missing.
- **`settings.json`** — permission allowlist (make/gcc/clang/gdb/valgrind,
  docker build+run, read-only git plus `git add`, edits confined to `libs/`,
  `apps/`, `include/`) and a deny list (`rm -rf`, reading `.env*`).

When adding tooling here, keep the split: portable project knowledge goes in
`AGENTS.md`, Claude-Code-specific mechanics go in `.claude/`.

## Working conventions

- The board maps to the coursework structure: epics for the shared **CoreStack** networking/persistence/crypto/logging layer, per-use-case issues (`UC1`–`UC11`), the Tetris port that reuses CoreStack, and deliverable/docs/process issues. Keep new backlog items consistent with that scheme.
- Commit attribution matters for grading (see backlog issue "Ensure Git commit attribution is clean per member") — be careful with author identity on commits.

## Use Case Specifications

- Use case specifications are stored in `architecture/use-cases/`.
- Only read the file(s) relevant to the current task. Avoid loading all use cases unless the task spans multiple features.
- A **thread** is defined as a sequence of alternating prompts and ASCII drawings that begins with an initial prompt and is passed between players over the course of the game.

## Domain Model

The domain model is documented in `architecture/diagrams/domain-class.md`.

Before implementing or modifying:
- Room management
- Game logic
- Player interactions
- Submission flow

Read the domain class diagram and treat it as the source of truth for entity relationships and ownership.

## Architecture Documentation

Before making architectural or data model changes, consult the relevant documentation under `architecture/`.

Important references:
- `architecture/use-cases/` — Functional requirements and use case specifications.
- `architecture/en/modules.md` — Module responsibilities.
- `architecture/en/flows.md` — System workflows.
