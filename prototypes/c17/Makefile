CC ?= cc
CFLAGS ?= -std=c17 -Wall -Wextra -Wpedantic -O2
TARGET := build/kidnet-gui
SOURCE := kidnet_gui.c
NUKLEAR_DIR := vendor
GLFW_CFLAGS := $(shell pkg-config --cflags glfw3 2>/dev/null)
GLFW_LIBS := $(shell pkg-config --libs glfw3 2>/dev/null)
SYSTEM := $(shell uname -s)

ifeq ($(strip $(GLFW_LIBS)),)
$(error GLFW 3 development files and pkg-config are required; see README.md)
endif

ifeq ($(SYSTEM),Darwin)
PLATFORM_LIBS := -framework OpenGL
CFLAGS += -Wno-gnu-offsetof-extensions
else ifeq ($(SYSTEM),Linux)
PLATFORM_LIBS := -lGL
else
$(error Unsupported platform: $(SYSTEM))
endif

.PHONY: all run clean

all: $(TARGET)

$(TARGET): $(SOURCE) $(NUKLEAR_DIR)/nuklear.h $(NUKLEAR_DIR)/nuklear_glfw_gl2.h
	mkdir -p build
	$(CC) $(CFLAGS) -I$(NUKLEAR_DIR) $(GLFW_CFLAGS) $(SOURCE) -o $(TARGET) $(GLFW_LIBS) $(PLATFORM_LIBS)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET)
