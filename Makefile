ROOT := $(CURDIR)

include $(ROOT)/config.mk

LIB_DIRS_ALL := $(sort $(dir $(wildcard $(ROOT)/libs/*/Makefile)))
APP_DIRS_ALL := $(sort $(dir $(wildcard $(ROOT)/apps/*/Makefile)))
LIB_DIRS := $(filter-out $(ROOT)/libs/template/,$(LIB_DIRS_ALL))
APP_DIRS := $(filter-out $(ROOT)/apps/template/,$(APP_DIRS_ALL))

.PHONY: all libs apps demos test debug debug-libs debug-apps debug-demos debug-test clean clean-debug help

all: libs apps

libs:
	@if [ -z "$(LIB_DIRS)" ]; then \
		printf 'No libraries found under libs/*/Makefile\n'; \
	else \
		for dir in $(LIB_DIRS); do \
			$(MAKE) -C "$$dir" ROOT="$(ROOT)" all; \
		done; \
	fi

apps:
	@if [ -z "$(APP_DIRS)" ]; then \
		printf 'No apps found under apps/*/Makefile\n'; \
	else \
		for dir in $(APP_DIRS); do \
			$(MAKE) -C "$$dir" ROOT="$(ROOT)" all; \
		done; \
	fi

demos:
	@if [ -z "$(LIB_DIRS)" ]; then \
		printf 'No libraries found under libs/*/Makefile\n'; \
	else \
		for dir in $(LIB_DIRS); do \
			$(MAKE) -C "$$dir" ROOT="$(ROOT)" demos; \
		done; \
	fi

test:
	@if [ -z "$(LIB_DIRS)" ]; then \
		printf 'No libraries found under libs/*/Makefile\n'; \
	else \
		for dir in $(LIB_DIRS); do \
			$(MAKE) -C "$$dir" ROOT="$(ROOT)" test; \
		done; \
	fi

debug:
	$(MAKE) BUILD_PROFILE=debug all

debug-libs:
	$(MAKE) BUILD_PROFILE=debug libs

debug-apps:
	$(MAKE) BUILD_PROFILE=debug apps

debug-demos:
	$(MAKE) BUILD_PROFILE=debug demos

debug-test:
	$(MAKE) BUILD_PROFILE=debug test

clean:
	@for dir in $(LIB_DIRS) $(APP_DIRS); do \
		$(MAKE) -C "$$dir" ROOT="$(ROOT)" clean; \
	done
	@$(RMDIR) "$(BUILD)"

clean-debug:
	$(MAKE) BUILD_PROFILE=debug clean

help:
	@printf 'Targets:\n'
	@printf '  make          Build all libraries and apps\n'
	@printf '  make libs     Build all libraries under libs/*\n'
	@printf '  make apps     Build all apps under apps/*\n'
	@printf '  make demos    Build all library demos\n'
	@printf '  make test     Build and run all library tests\n'
	@printf '  make debug    Build all targets with BUILD_PROFILE=debug\n'
	@printf '  make debug-test  Run library tests with debug flags\n'
	@printf '  make clean    Remove build outputs\n'
	@printf '  make clean-debug  Remove debug build outputs\n'
