---
description: Run the draw_guess client and server --self-test smoke checks
allowed-tools: Bash(docker run:*), Bash(docker build:*)
---

Run the app-level smoke tests inside the `arsekey-dev` container. Build the apps
first if needed, then run each self-test:

```sh
docker run --rm -v "$(pwd)":/workspace arsekey-dev sh -c '\
  make apps && \
  ./build/apps/draw_guess/draw_guess --self-test && \
  ./build/apps/draw_guess_server/draw_guess_server --self-test'
```

If the image is missing, build it first with `docker build -t arsekey-dev .`.

Report the exit status and output of each self-test.
