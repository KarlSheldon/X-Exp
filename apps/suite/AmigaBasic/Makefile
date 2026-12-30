.PHONY: all host host-test amiga icon clean

CORE_SRCS := \
	src/math68060.c \
	src/audio.c \
	src/github.c \
	src/help.c \
	src/error.c \
	src/lexer.c \
	src/program.c \
	src/vars.c \
	src/fileio.c \
	src/eval.c \
	src/exec.c \
	src/gfx_draw.c \
	src/ide.c

HOST_SRCS := $(CORE_SRCS) src/host_gfx.c src/main.c
AMIGA_SRCS := $(CORE_SRCS) src/amiga_gfx.c src/amiga_sys.c src/main.c

NO_BUILTIN_MATH := \
	-fno-builtin-sin -fno-builtin-cos -fno-builtin-tan \
	-fno-builtin-atan -fno-builtin-exp -fno-builtin-log \
	-fno-builtin-log10 -fno-builtin-pow

HOST_CC := gcc
HOST_CFLAGS := -std=c99 -O2 -Wall -Wextra -fno-strict-aliasing -D_DEFAULT_SOURCE $(NO_BUILTIN_MATH)
HOST_LDFLAGS := -lm

AMIGA_CC := m68k-amigaos-gcc
AMIGA_CFLAGS := -m68060 -m68881 -O2 -std=c99 -Wall -Wextra -fno-strict-aliasing $(NO_BUILTIN_MATH) -D__AMIGA__ -noixemul
AMIGA_LDFLAGS := -noixemul -lm

all: host

host: build/host/AmigaBasic

build/host/AmigaBasic: $(HOST_SRCS) src/amigabasic.h src/audio.h src/github.h src/help.h src/gfx.h src/ide.h src/math68060.h
	@mkdir -p build/host
	$(HOST_CC) $(HOST_CFLAGS) $(HOST_SRCS) -o $@ $(HOST_LDFLAGS)

host-test: build/host/test_amigabasic
	./build/host/test_amigabasic

build/host/test_amigabasic: $(CORE_SRCS) src/host_gfx.c tests/test_amigabasic.c src/amigabasic.h src/audio.h src/github.h src/help.h src/gfx.h src/ide.h src/math68060.h
	@mkdir -p build/host
	$(HOST_CC) $(HOST_CFLAGS) $(CORE_SRCS) src/host_gfx.c tests/test_amigabasic.c -o $@ $(HOST_LDFLAGS)

amiga: build/amiga/AmigaBasic icon

build/amiga/AmigaBasic: $(AMIGA_SRCS) src/amigabasic.h src/audio.h src/github.h src/help.h src/gfx.h src/ide.h src/math68060.h src/cgx_minimal.h
	@mkdir -p build/amiga
	$(AMIGA_CC) $(AMIGA_CFLAGS) $(AMIGA_SRCS) -o $@ $(AMIGA_LDFLAGS)

icon: build/amiga/AmigaBasic.info

build/amiga/AmigaBasic.info: tools/make_amiga_icon.py
	@mkdir -p build/amiga
	python3 tools/make_amiga_icon.py $@

clean:
	rm -rf build dist
