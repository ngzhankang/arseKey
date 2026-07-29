---
description: Build and run every lib's tests in the arsekey-dev Docker container
allowed-tools: Bash(docker run:*), Bash(docker build:*)
---

Build and run the test suite inside the `arsekey-dev` container (the host path
has spaces, so `make` only works mounted at `/workspace`):

```sh
docker run --rm -v "$(pwd)":/workspace arsekey-dev make test
```

If the image is missing, build it first with `docker build -t arsekey-dev .`.

Summarize which tests passed and failed. Quote the exact failure output for any
that fail — do not attempt fixes unless I ask.
