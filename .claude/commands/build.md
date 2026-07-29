---
description: Build all libs and apps in the arsekey-dev Docker container
allowed-tools: Bash(docker run:*), Bash(docker build:*)
---

Build the project inside the `arsekey-dev` toolchain container. This is required
because the repo's absolute path contains spaces, so a bare `make` fails on the
host (GNU Make can't handle spaces in `$(CURDIR)`); mounting to `/workspace`
sidesteps it.

```sh
docker run --rm -v "$(pwd)":/workspace arsekey-dev make
```

If the image doesn't exist yet, build it first with
`docker build -t arsekey-dev .`, then re-run the command above.

Report any compiler warnings or errors verbatim. Do not fix them unless I ask.
