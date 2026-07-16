# apps

Each subdirectory is an independently buildable application or game.

`template/` is the skeleton for new apps; copy it, rename the directory, and update `APP_NAME` to match. The top-level `Makefile` skips this directory by default.

An app declares its sources and library dependencies through its own `Makefile`:

```make
ROOT ?= ../..

APP_NAME := game
APP_SRCS := $(wildcard src/*.c)
APP_LIBS := tui input

include $(ROOT)/mk/app.mk
```

List `APP_LIBS` in static-link order: consumers first, dependencies after.

Common targets:

```sh
make
make run
make debug
make debug-run
make clean
make clean-debug
```
