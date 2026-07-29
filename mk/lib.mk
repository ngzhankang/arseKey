ifndef ROOT
$(error ROOT must be set before including mk/lib.mk)
endif

include $(ROOT)/config.mk

ifndef LIB_NAME
$(error LIB_NAME must be set before including mk/lib.mk)
endif

LIB_SRCS ?= $(wildcard src/*.c)
LIB_TEST_SRCS ?= $(wildcard tests/*.c)
LIB_DEMO_SRCS ?= $(wildcard demos/*.c)
LIB_DEPS ?=
LIB_CORESTACK_DEPS ?=
LIB_USE_UNITY ?=
LIB_CPPFLAGS ?=
LIB_CFLAGS ?=
LIB_LDFLAGS ?=
LIB_LDLIBS ?=

LIB_BUILD := $(BUILD)/libs/$(LIB_NAME)
LIB_OBJ_DIR := $(LIB_BUILD)/obj
LIB_TARGET := $(BUILD)/libs/lib$(LIB_NAME).a
LIB_OBJECTS := $(patsubst %.c,$(LIB_OBJ_DIR)/%.o,$(LIB_SRCS))
LIB_DEP_TARGETS := $(addprefix $(BUILD)/libs/lib,$(addsuffix .a,$(LIB_DEPS)))
LIB_DEP_CPPFLAGS := $(addprefix -I$(ROOT)/libs/,$(addsuffix /include,$(LIB_DEPS)))
LIB_PUBLIC_CPPFLAGS := -I$(CURDIR)/include

LIB_CORESTACK_DEP_TARGETS := $(addprefix $(CORESTACK_BUILD)/lib,$(addsuffix .a,$(LIB_CORESTACK_DEPS)))
LIB_CORESTACK_CPPFLAGS := $(if $(LIB_CORESTACK_DEPS),-I$(CORESTACK_ROOT)/include)

LIB_UNITY_TARGET := $(if $(LIB_USE_UNITY),$(UNITY_TARGET))
LIB_UNITY_CPPFLAGS := $(if $(LIB_USE_UNITY),-I$(UNITY_ROOT)/src)

LIB_DEMO_BINS := $(patsubst demos/%.c,$(BUILD)/demos/$(LIB_NAME)/%,$(LIB_DEMO_SRCS))
LIB_TEST_BINS := $(patsubst tests/%.c,$(BUILD)/tests/$(LIB_NAME)/%,$(LIB_TEST_SRCS))

.PHONY: all lib demos demo test debug debug-demos debug-test clean clean-debug

all: lib

lib: $(LIB_TARGET)

demos demo: lib $(LIB_DEMO_BINS)
	@if [ -d assets ]; then \
		mkdir -p "$(BUILD)/demos/$(LIB_NAME)"; \
		cp -R assets "$(BUILD)/demos/$(LIB_NAME)/"; \
	fi

test: lib $(LIB_TEST_BINS)
	@if [ -z "$(LIB_TEST_BINS)" ]; then \
		printf 'No tests for %s\n' "$(LIB_NAME)"; \
	else \
		set -e; \
		for test_bin in $(LIB_TEST_BINS); do \
			printf 'RUN %s\n' "$$test_bin"; \
			"$$test_bin"; \
		done; \
	fi

debug:
	$(MAKE) BUILD_PROFILE=debug all

debug-demos:
	$(MAKE) BUILD_PROFILE=debug demos

debug-test:
	$(MAKE) BUILD_PROFILE=debug test

$(LIB_TARGET): $(LIB_OBJECTS)
	@mkdir -p "$(@D)"
	$(AR) rcs "$@" $^

$(LIB_OBJ_DIR)/%.o: %.c
	@mkdir -p "$(@D)"
	$(CC) $(CPPFLAGS) $(LIB_PUBLIC_CPPFLAGS) $(LIB_DEP_CPPFLAGS) $(LIB_CORESTACK_CPPFLAGS) $(LIB_CPPFLAGS) $(CFLAGS) $(LIB_CFLAGS) -MMD -MP -c "$<" -o "$@"

$(BUILD)/demos/$(LIB_NAME)/%: demos/%.c $(LIB_TARGET) $(LIB_DEP_TARGETS) $(LIB_CORESTACK_DEP_TARGETS)
	@mkdir -p "$(@D)"
	$(CC) $(CPPFLAGS) $(LIB_PUBLIC_CPPFLAGS) $(LIB_DEP_CPPFLAGS) $(LIB_CORESTACK_CPPFLAGS) $(LIB_CPPFLAGS) $(CFLAGS) $(LIB_CFLAGS) "$<" $(LIB_TARGET) $(LIB_DEP_TARGETS) $(LIB_CORESTACK_DEP_TARGETS) $(LDFLAGS) $(LIB_LDFLAGS) $(LDLIBS) $(LIB_LDLIBS) -o "$@"

$(BUILD)/tests/$(LIB_NAME)/%: tests/%.c $(LIB_TARGET) $(LIB_DEP_TARGETS) $(LIB_CORESTACK_DEP_TARGETS) $(LIB_UNITY_TARGET)
	@mkdir -p "$(@D)"
	$(CC) $(CPPFLAGS) $(LIB_PUBLIC_CPPFLAGS) $(LIB_DEP_CPPFLAGS) $(LIB_CORESTACK_CPPFLAGS) $(LIB_UNITY_CPPFLAGS) $(LIB_CPPFLAGS) $(CFLAGS) $(LIB_CFLAGS) "$<" $(LIB_TARGET) $(LIB_DEP_TARGETS) $(LIB_CORESTACK_DEP_TARGETS) $(LIB_UNITY_TARGET) $(LDFLAGS) $(LIB_LDFLAGS) $(LDLIBS) $(LIB_LDLIBS) -o "$@"

$(BUILD)/libs/lib%.a:
	$(MAKE) -C "$(ROOT)/libs/$*" ROOT="$(ROOT)" all

$(CORESTACK_BUILD)/lib%.a:
	@mkdir -p "$(CORESTACK_BUILD)"
	$(CMAKE) -S "$(CORESTACK_ROOT)" -B "$(CORESTACK_BUILD)"
	$(CMAKE) --build "$(CORESTACK_BUILD)" --target $*

$(UNITY_TARGET): $(UNITY_ROOT)/src/unity.c $(UNITY_ROOT)/src/unity_internals.h $(UNITY_ROOT)/src/unity.h
	@mkdir -p "$(@D)"
	$(CC) $(CPPFLAGS) -I$(UNITY_ROOT)/src $(CFLAGS) -c "$(UNITY_ROOT)/src/unity.c" -o "$(@D)/unity.o"
	$(AR) rcs "$@" "$(@D)/unity.o"

clean:
	$(RMDIR) "$(LIB_BUILD)" "$(BUILD)/demos/$(LIB_NAME)" "$(BUILD)/tests/$(LIB_NAME)"

clean-debug:
	$(MAKE) BUILD_PROFILE=debug clean

-include $(LIB_OBJECTS:.o=.d)
