ROOT ?= ../..

APP_NAME := draw_guess
APP_SRCS := $(wildcard src/*.c) \
	$(wildcard src/client/*.c) \
	$(wildcard src/adapters/*.c) \
	$(wildcard src/testing/*.c)
APP_LIBS := draw_room draw_game draw_protocol draw_canvas
APP_CORESTACK_LIBS := tui
APP_CPPFLAGS := -Isrc

include $(ROOT)/mk/app.mk

.PHONY: check

check: all
	"$(APP_TARGET)" --self-test
