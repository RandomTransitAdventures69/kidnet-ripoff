CC ?= cc
CFLAGS ?= -std=c17 -Wall -Wextra -Wpedantic -O2
TARGET := build/kidnet-gui
SOURCE := kidnet_gui.c kidnet_data.c
NUKLEAR_DIR := vendor
GLFW_CFLAGS := $(shell pkg-config --cflags glfw3 2>/dev/null)
GLFW_LIBS := $(shell pkg-config --libs glfw3 2>/dev/null)
SQLITE_CFLAGS := $(shell pkg-config --cflags sqlite3 2>/dev/null)
SQLITE_LIBS := $(shell pkg-config --libs sqlite3 2>/dev/null)
SYSTEM := $(shell uname -s)

ifeq ($(strip $(GLFW_LIBS)),)
$(error GLFW 3 development files and pkg-config are required; see README.md)
endif
ifeq ($(strip $(SQLITE_LIBS)),)
$(error SQLite development files and pkg-config are required; see README.md)
endif

ifeq ($(SYSTEM),Darwin)
PLATFORM_LIBS := -framework OpenGL
CFLAGS += -Wno-gnu-offsetof-extensions
else ifeq ($(SYSTEM),Linux)
PLATFORM_LIBS := -lGL
else
$(error Unsupported platform: $(SYSTEM))
endif

.PHONY: all run test clean

all: $(TARGET)

$(TARGET): $(SOURCE) kidnet_data.h $(NUKLEAR_DIR)/nuklear.h $(NUKLEAR_DIR)/nuklear_glfw_gl2.h $(NUKLEAR_DIR)/jsmn.h
	mkdir -p build
	$(CC) $(CFLAGS) -I$(NUKLEAR_DIR) $(GLFW_CFLAGS) $(SQLITE_CFLAGS) $(SOURCE) -o $(TARGET) $(GLFW_LIBS) $(SQLITE_LIBS) $(PLATFORM_LIBS)

run: $(TARGET)
	./$(TARGET)

build/kidnet-data-test: kidnet_data_test.c kidnet_data.c kidnet_data.h $(NUKLEAR_DIR)/jsmn.h
	mkdir -p build
	$(CC) $(CFLAGS) -I$(NUKLEAR_DIR) $(SQLITE_CFLAGS) kidnet_data_test.c kidnet_data.c -o $@ $(SQLITE_LIBS)

test: build/kidnet-data-test
	./build/kidnet-data-test ../../content_samples

clean:
	rm -f $(TARGET) build/kidnet-data-test
