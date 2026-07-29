ifndef ROOT
ROOT := $(abspath .)
endif

CC ?= cc
AR ?= ar

CSTD ?= -std=c11
WARN ?= -Wall -Wextra -Wpedantic

CPPFLAGS ?=
CFLAGS ?=
LDFLAGS ?=
LDLIBS ?=

BUILD_PROFILE ?= dev

ifeq ($(BUILD_PROFILE),debug)
BUILD ?= $(ROOT)/build/debug
OPT ?= -O0 -g3 -fno-omit-frame-pointer
CPPFLAGS += -DTG_DEBUG=1
else
BUILD ?= $(ROOT)/build
OPT ?= -O0 -g
endif

CPPFLAGS += -I$(ROOT)/include
CFLAGS += $(CSTD) $(WARN) $(OPT)

RM ?= rm -f
RMDIR ?= rm -rf

CMAKE ?= cmake
CORESTACK_ROOT ?= $(ROOT)/third_party/corestack
CORESTACK_BUILD ?= $(BUILD)/corestack

UNITY_ROOT ?= $(ROOT)/third_party/unity
UNITY_BUILD ?= $(BUILD)/third_party/unity
UNITY_TARGET ?= $(UNITY_BUILD)/libunity.a
