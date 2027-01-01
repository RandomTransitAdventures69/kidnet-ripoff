CC ?= cc
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
PLATFORM_DEFS := -D_DARWIN_C_SOURCE
else
PLATFORM_DEFS := -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE
endif

CFLAGS ?= -O2 -g
STRICT_CFLAGS = -std=c17 -Wall -Wextra -Wpedantic -Werror $(PLATFORM_DEFS) $(CFLAGS)
GTK_CFLAGS := $(shell pkg-config --cflags gtk4)
GTK_LIBS := $(shell pkg-config --libs gtk4)
SQLITE_CFLAGS := $(shell pkg-config --cflags sqlite3 2>/dev/null)
SQLITE_LIBS := $(shell pkg-config --libs sqlite3 2>/dev/null)
ifeq ($(strip $(SQLITE_LIBS)),)
SQLITE_LIBS := -lsqlite3
endif

SRC_DIR = src
BUILD_DIR = build
OBJ_DIR = $(BUILD_DIR)/obj
TEST_OBJ_DIR = $(BUILD_DIR)/test-obj
TEST_DIR = tests_c

CORE_SRCS = \
	$(SRC_DIR)/util.c \
	$(SRC_DIR)/db.c \
	$(SRC_DIR)/profile.c \
	$(SRC_DIR)/progress.c \
	$(SRC_DIR)/settings.c \
	$(SRC_DIR)/content.c \
	$(SRC_DIR)/parent.c \
	$(SRC_DIR)/games.c \
	$(SRC_DIR)/net.c \
	$(SRC_DIR)/audio.c

APP_SRCS = $(CORE_SRCS) $(SRC_DIR)/ui.c $(SRC_DIR)/main.c
TEST_SRCS = $(CORE_SRCS) $(TEST_DIR)/test_kidnet.c

APP_OBJS = $(patsubst %.c,$(OBJ_DIR)/%.o,$(notdir $(APP_SRCS)))
TEST_OBJS = $(patsubst %.c,$(TEST_OBJ_DIR)/%.o,$(notdir $(TEST_SRCS)))
DEPS = $(APP_OBJS:.o=.d) $(TEST_OBJS:.o=.d)

APP = $(BUILD_DIR)/kidnet
TEST_BIN = $(BUILD_DIR)/kidnet-tests
SAN_TEST_BIN = $(BUILD_DIR)/kidnet-tests-asan

.PHONY: all clean test test-sanitizer run test-ui-smoke

all: $(APP)

$(BUILD_DIR) $(OBJ_DIR) $(TEST_OBJ_DIR):
	mkdir -p $@

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c | $(OBJ_DIR)
	$(CC) $(STRICT_CFLAGS) $(GTK_CFLAGS) $(SQLITE_CFLAGS) -I$(SRC_DIR) -MMD -MP -c $< -o $@

$(TEST_OBJ_DIR)/%.o: $(SRC_DIR)/%.c | $(TEST_OBJ_DIR)
	$(CC) $(STRICT_CFLAGS) $(SQLITE_CFLAGS) -I$(SRC_DIR) -MMD -MP -c $< -o $@

$(TEST_OBJ_DIR)/test_kidnet.o: $(TEST_DIR)/test_kidnet.c | $(TEST_OBJ_DIR)
	$(CC) $(STRICT_CFLAGS) $(SQLITE_CFLAGS) -I$(SRC_DIR) -MMD -MP -c $< -o $@

$(APP): $(APP_OBJS)
	$(CC) $(STRICT_CFLAGS) -o $@ $(APP_OBJS) $(GTK_LIBS) $(SQLITE_LIBS)

$(TEST_BIN): $(TEST_OBJS)
	$(CC) $(STRICT_CFLAGS) -o $@ $(TEST_OBJS) $(SQLITE_LIBS)

test: $(TEST_BIN)
	./$(TEST_BIN)

ifeq ($(UNAME_S),Darwin)
ASAN_OPTIONS_RUN = detect_leaks=0
else
ASAN_OPTIONS_RUN = detect_leaks=1
endif

test-sanitizer:
	$(CC) -std=c17 -Wall -Wextra -Wpedantic -Werror $(PLATFORM_DEFS) -O1 -g \
		-fsanitize=address,undefined -fno-omit-frame-pointer \
		$(SQLITE_CFLAGS) -I$(SRC_DIR) \
		$(TEST_SRCS) -o $(SAN_TEST_BIN) $(SQLITE_LIBS)
	ASAN_OPTIONS=$(ASAN_OPTIONS_RUN) UBSAN_OPTIONS=halt_on_error=1 ./$(SAN_TEST_BIN)

UI_SMOKE_BIN = $(BUILD_DIR)/kidnet-ui-smoke
UI_SMOKE_SRCS = \
	$(SRC_DIR)/util.c \
	$(SRC_DIR)/db.c \
	$(SRC_DIR)/profile.c \
	$(SRC_DIR)/progress.c \
	$(SRC_DIR)/settings.c \
	$(SRC_DIR)/content.c \
	$(SRC_DIR)/parent.c \
	$(SRC_DIR)/games.c \
	$(SRC_DIR)/net.c \
	$(SRC_DIR)/audio.c \
	$(TEST_DIR)/ui_smoke.c

test-ui-smoke:
	$(CC) -std=c17 -Wall -Wextra -Wpedantic -Werror -Wno-unused-function $(PLATFORM_DEFS) -O1 -g \
		-fsanitize=address,undefined -fno-omit-frame-pointer \
		$(GTK_CFLAGS) $(SQLITE_CFLAGS) -I$(SRC_DIR) \
		$(UI_SMOKE_SRCS) -o $(UI_SMOKE_BIN) $(GTK_LIBS) $(SQLITE_LIBS)
	ASAN_OPTIONS=$(ASAN_OPTIONS_RUN) UBSAN_OPTIONS=halt_on_error=1 ./$(UI_SMOKE_BIN)

run: $(APP)
	./$(APP)

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)
