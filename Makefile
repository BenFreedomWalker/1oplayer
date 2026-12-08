CC ?= cc
AR ?= ar
BUILD ?= build
TARGET ?= native

CPPFLAGS += -Iinclude
CFLAGS ?= -O2
CFLAGS += -std=c99 -Wall -Wextra

COMMON_SRC = src/player.c src/decoder_opus.c
COMMON_OBJ = $(COMMON_SRC:src/%.c=$(BUILD)/%.o)

ifeq ($(TARGET),windows-xp)
CC = i686-w64-mingw32-gcc
CPPFLAGS += -D_WIN32_WINNT=0x0501 -DWINVER=0x0501
CFLAGS += -m32
LDLIBS += -lwinmm -lcomctl32
PLATFORM_SRC = src/audio_winmm.c src/gui_win32.c
else
LDLIBS += -lasound -lX11 -lpthread
PLATFORM_SRC = src/audio_alsa.c src/gui_x11.c
endif

PLATFORM_OBJ = $(PLATFORM_SRC:src/%.c=$(BUILD)/%.o)
OBJECTS = $(COMMON_OBJ) $(PLATFORM_OBJ)

.PHONY: all clean windows-xp linux check-deps

all: $(BUILD)/1oplayer

windows-xp:
	$(MAKE) TARGET=windows-xp BUILD=build/win32 all

linux:
	$(MAKE) TARGET=linux BUILD=build/linux all

$(BUILD)/1oplayer: $(OBJECTS)
	$(CC) $(CFLAGS) $(OBJECTS) -o $@ $(LDLIBS)

$(BUILD)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

clean:
	rm -rf build
