CC = cc
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
PLATFORM_DEFS := -D_DARWIN_C_SOURCE
else
PLATFORM_DEFS := -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE
endif
CFLAGS = -std=c17 -Wall -Wextra -Wpedantic -Werror $(PLATFORM_DEFS)
GTK_CFLAGS := $(shell pkg-config --cflags gtk4)
GTK_LIBS := $(shell pkg-config --libs gtk4)
SQLITE_CFLAGS := $(shell pkg-config --cflags sqlite3 2>/dev/null)
SQLITE_LIBS := $(shell pkg-config --libs sqlite3 2>/dev/null)
ifeq ($(strip $(SQLITE_LIBS)),)
SQLITE_LIBS := -lsqlite3
endif

SRC_DIR = src
BUILD_DIR = build
TEST_DIR = tests_c

APP_SRCS = \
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
	$(SRC_DIR)/ui.c \
	$(SRC_DIR)/main.c

TEST_SRCS = \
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
	$(TEST_DIR)/test_kidnet.c

APP_OBJS = $(APP_SRCS:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)
APP_OBJS := $(APP_OBJS:$(TEST_DIR)/%.c=$(BUILD_DIR)/%.o)
TEST_OBJS = $(TEST_SRCS:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)
TEST_OBJS := $(TEST_OBJS:$(TEST_DIR)/%.c=$(BUILD_DIR)/%.o)

APP = $(BUILD_DIR)/kidnet
TEST_BIN = $(BUILD_DIR)/kidnet-tests

.PHONY: all clean test run

all: $(APP)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(GTK_CFLAGS) $(SQLITE_CFLAGS) -I$(SRC_DIR) -c $< -o $@

$(BUILD_DIR)/test_kidnet.o: $(TEST_DIR)/test_kidnet.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(GTK_CFLAGS) $(SQLITE_CFLAGS) -I$(SRC_DIR) -c $< -o $@

$(APP): $(APP_OBJS)
	$(CC) $(CFLAGS) -o $@ $(APP_OBJS) $(GTK_LIBS) $(SQLITE_LIBS)

$(TEST_BIN): $(TEST_OBJS)
	$(CC) $(CFLAGS) -o $@ $(TEST_OBJS) $(GTK_LIBS) $(SQLITE_LIBS)

run: $(APP)
	./$(APP)

test: $(TEST_BIN)
	./$(TEST_BIN)

clean:
	rm -rf $(BUILD_DIR)
