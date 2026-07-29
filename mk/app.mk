ifndef ROOT
$(error ROOT must be set before including mk/app.mk)
endif

include $(ROOT)/config.mk

ifndef APP_NAME
$(error APP_NAME must be set before including mk/app.mk)
endif

APP_SRCS ?= $(wildcard src/*.c)
APP_LIBS ?=
APP_CORESTACK_LIBS ?=
APP_CPPFLAGS ?=
APP_CFLAGS ?=
APP_LDFLAGS ?=
APP_LDLIBS ?=

APP_BUILD := $(BUILD)/apps/$(APP_NAME)
APP_OBJ_DIR := $(APP_BUILD)/obj
APP_TARGET := $(APP_BUILD)/$(APP_NAME)
APP_OBJECTS := $(patsubst %.c,$(APP_OBJ_DIR)/%.o,$(APP_SRCS))
APP_LIB_TARGETS := $(addprefix $(BUILD)/libs/lib,$(addsuffix .a,$(APP_LIBS)))
APP_LIB_CPPFLAGS := $(addprefix -I$(ROOT)/libs/,$(addsuffix /include,$(APP_LIBS)))

APP_CORESTACK_LIB_TARGETS := $(addprefix $(CORESTACK_BUILD)/lib,$(addsuffix .a,$(APP_CORESTACK_LIBS)))
APP_CORESTACK_CPPFLAGS := $(if $(APP_CORESTACK_LIBS),-I$(CORESTACK_ROOT)/include)

.PHONY: all run assets debug debug-run clean clean-debug

all: $(APP_TARGET) assets

run: all
	"$(APP_TARGET)"

debug:
	$(MAKE) BUILD_PROFILE=debug all

debug-run:
	$(MAKE) BUILD_PROFILE=debug run

assets:
	@if [ -d assets ]; then \
		mkdir -p "$(APP_BUILD)"; \
		cp -R assets "$(APP_BUILD)/"; \
	fi

$(APP_TARGET): $(APP_OBJECTS) $(APP_LIB_TARGETS) $(APP_CORESTACK_LIB_TARGETS)
	@mkdir -p "$(@D)"
	$(CC) $(LDFLAGS) $(APP_LDFLAGS) $^ $(LDLIBS) $(APP_LDLIBS) -o "$@"

$(APP_OBJ_DIR)/%.o: %.c
	@mkdir -p "$(@D)"
	$(CC) $(CPPFLAGS) $(APP_LIB_CPPFLAGS) $(APP_CORESTACK_CPPFLAGS) $(APP_CPPFLAGS) $(CFLAGS) $(APP_CFLAGS) -MMD -MP -c "$<" -o "$@"

$(BUILD)/libs/lib%.a:
	$(MAKE) -C "$(ROOT)/libs/$*" ROOT="$(ROOT)" all

$(CORESTACK_BUILD)/lib%.a:
	@mkdir -p "$(CORESTACK_BUILD)"
	$(CMAKE) -S "$(CORESTACK_ROOT)" -B "$(CORESTACK_BUILD)"
	$(CMAKE) --build "$(CORESTACK_BUILD)" --target $*

clean:
	$(RMDIR) "$(APP_BUILD)"

clean-debug:
	$(MAKE) BUILD_PROFILE=debug clean

-include $(APP_OBJECTS:.o=.d)
