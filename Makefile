CC ?= cc
CXX ?= c++
WINDRES ?= windres
BUILD ?= build

ifeq ($(origin TARGET),undefined)
ifneq ($(MSYSTEM),)
TARGET := windows
else ifeq ($(OS),Windows_NT)
TARGET := windows
else
TARGET := linux
endif
endif

ifeq ($(strip $(PKG_CONFIG)),)
PKG_CONFIG := pkg-config
endif

ifeq ($(TARGET),windows-95)
WIN95_PKG_CONFIG = env -u PKG_CONFIG_PATH -u PKG_CONFIG_SYSTEM_INCLUDE_PATH -u PKG_CONFIG_SYSTEM_LIBRARY_PATH PKG_CONFIG_LIBDIR=/mingw32/lib/pkgconfig:/mingw32/share/pkgconfig /mingw32/bin/pkg-config
OPUS_CFLAGS = $(shell $(WIN95_PKG_CONFIG) --cflags opusfile 2>/dev/null)
OPUS_LIBS = $(shell $(WIN95_PKG_CONFIG) --libs opusfile 2>/dev/null)
OPUS_STATIC_LIBS = $(shell $(WIN95_PKG_CONFIG) --static --libs opusfile 2>/dev/null)
else
OPUS_CFLAGS ?= $(shell $(PKG_CONFIG) --cflags opusfile 2>/dev/null)
OPUS_LIBS ?= $(shell $(PKG_CONFIG) --libs opusfile 2>/dev/null)
OPUS_STATIC_LIBS ?= $(shell $(PKG_CONFIG) --static --libs opusfile 2>/dev/null)
endif

CPPFLAGS += -Iinclude $(OPUS_CFLAGS)
CFLAGS ?= -O2
CFLAGS += -std=c99 -Wall -Wextra
CXXFLAGS ?= -O2
CXXFLAGS += -std=c++11 -Wall -Wextra

COMMON_SRC = src/player.c src/decoder_opus.c
COMMON_OBJ = $(COMMON_SRC:src/%.c=$(BUILD)/%.o)

ifneq ($(filter windows windows-xp windows-95,$(TARGET)),)
ifeq ($(TARGET),windows-95)
PLATFORM_SRC = src/win95/audio_win95.c src/win95/gui_win95.c
PLATFORM_CPP_SRC =
LDLIBS += -lwinmm -lcomdlg32
LDLIBS += -Wl,-Bstatic $(OPUS_STATIC_LIBS) -Wl,-Bdynamic
LINK = $(CC)
else
PLATFORM_SRC = src/audio_winmm.c src/gui_win32.c
PLATFORM_CPP_SRC =
RESOURCE_OBJ = $(BUILD)/1oplayer-res.o
LDLIBS += -lwinmm -lcomdlg32 -lcomctl32 -lshell32 -lole32
LDLIBS += -Wl,-Bstatic $(OPUS_STATIC_LIBS) -Wl,-Bdynamic
LINK = $(CC)
endif
else ifeq ($(TARGET),linux-x11)
CPPFLAGS += -D_DEFAULT_SOURCE
PLATFORM_SRC = src/audio_alsa.c src/gui_x11.c
PLATFORM_CPP_SRC =
LDLIBS += -lasound -lX11 -lpthread $(OPUS_LIBS)
LINK = $(CC)
else
CPPFLAGS += -D_DEFAULT_SOURCE
PLATFORM_SRC = src/audio_alsa.c
PLATFORM_CPP_SRC = src/gui_fltk.cpp
FLTK_CXXFLAGS ?= $(shell fltk-config --cxxflags 2>/dev/null)
FLTK_LIBS ?= $(shell fltk-config --ldflags 2>/dev/null)
LDLIBS += -lasound -lpthread $(OPUS_LIBS) $(FLTK_LIBS)
LINK = $(CXX)
endif

ifeq ($(TARGET),windows-95)
CC = i686-w64-mingw32-gcc
CPPFLAGS += -D_WIN32_WINNT=0x0400 -DWINVER=0x0400
CFLAGS += -m32
LDFLAGS += -m32 -mwindows -static -static-libgcc -Wl,--subsystem,windows:4.0
else ifeq ($(TARGET),windows-xp)
CC = i686-w64-mingw32-gcc
WINDRES = i686-w64-mingw32-windres
CPPFLAGS += -D_WIN32_WINNT=0x0501 -DWINVER=0x0501
CFLAGS += -m32
LDFLAGS += -mwindows -Wl,--major-subsystem-version,5 -Wl,--minor-subsystem-version,1
else ifeq ($(TARGET),windows)
LDFLAGS += -mwindows
endif

PLATFORM_OBJ = $(PLATFORM_SRC:src/%.c=$(BUILD)/%.o)
PLATFORM_CPP_OBJ = $(PLATFORM_CPP_SRC:src/%.cpp=$(BUILD)/%.o)
OBJECTS = $(COMMON_OBJ) $(PLATFORM_OBJ) $(PLATFORM_CPP_OBJ) $(RESOURCE_OBJ)

.PHONY: all clean windows windows-xp win95 linux linux-x11

all: $(BUILD)/1oplayer

windows:
	$(MAKE) TARGET=windows BUILD=build/windows all

windows-xp:
	$(MAKE) TARGET=windows-xp BUILD=build/win32 all

win95:
	$(MAKE) TARGET=windows-95 BUILD=build/win95 all

linux:
	$(MAKE) TARGET=linux BUILD=build/linux all

linux-x11:
	$(MAKE) TARGET=linux-x11 BUILD=build/linux-x11 all

$(BUILD)/1oplayer: $(OBJECTS)
	$(LINK) $(CFLAGS) $(LDFLAGS) $(OBJECTS) -o $@ $(LDLIBS)

$(BUILD)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(FLTK_CXXFLAGS) -c $< -o $@

$(BUILD)/1oplayer-res.o: src/1oplayer.rc assets/1oplayer.ico
	@mkdir -p $(dir $@)
	$(WINDRES) -I. $< -O coff -o $@

clean:
	rm -rf build
