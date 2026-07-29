ROOT ?= ../..

APP_NAME := draw_guess_server
APP_SRCS := $(wildcard src/*.c) $(wildcard src/server/*.c)
APP_LIBS := draw_room draw_game draw_protocol draw_canvas
APP_CPPFLAGS := -Isrc

include $(ROOT)/mk/app.mk

.PHONY: check

check: all
	"$(APP_TARGET)" --self-test
