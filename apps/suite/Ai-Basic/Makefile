# ABasiC 1.0 (MetaComCo ABasiC + Rev-A Errata)
# Native AmigaOS 3.1+ MC68060/FPU (RTG & AGA) + Host regression builds

CROSS    ?= m68k-amigaos-gcc
HOSTCC   ?= cc

COMMON_WARN := -Wall -Wextra -fno-strict-aliasing
AMIGA_FLAGS := -m68060 -m68881 -O2 -std=c99 $(COMMON_WARN) -D__AMIGA__
HOST_FLAGS  := -O2 -std=c99 -D_DEFAULT_SOURCE $(COMMON_WARN)

CORE_SRC := src/error.c src/lexer.c src/program.c src/vars.c \
            src/eval.c src/fileio.c src/exec.c src/gfx_draw.c src/github.c src/help.c src/ide.c
AMIGA_SRC := $(CORE_SRC) src/amiga_gfx.c src/amiga_sys.c src/main.c
HOST_SRC  := $(CORE_SRC) src/host_gfx.c src/main.c
TEST_SRC  := $(CORE_SRC) src/host_gfx.c tests/test_abasic.c

.PHONY: all host host-test amiga clean icon

all: amiga

host: build/host/abasic

build/host/abasic: $(HOST_SRC) src/abasic.h src/gfx.h src/github.h src/help.h src/ide.h src/font8x8.h
	@mkdir -p build/host
	$(HOSTCC) $(HOST_FLAGS) -Isrc $(HOST_SRC) -lm -o $@

build/host/test_abasic: $(TEST_SRC) src/abasic.h src/gfx.h src/github.h src/help.h src/ide.h src/font8x8.h
	@mkdir -p build/host
	$(HOSTCC) $(HOST_FLAGS) -Isrc $(TEST_SRC) -lm -o $@

host-test: build/host/test_abasic
	./build/host/test_abasic

amiga: build/amiga/ABasiC

build/amiga/ABasiC: $(AMIGA_SRC) src/abasic.h src/gfx.h src/github.h src/help.h src/ide.h src/font8x8.h src/cgx_minimal.h
	@mkdir -p build/amiga
	$(CROSS) $(AMIGA_FLAGS) -Isrc -noixemul $(AMIGA_SRC) -lm -o $@

icon: build/amiga/ABasiC.info

build/amiga/ABasiC.info: tools/make_amiga_icon.py
	@mkdir -p build/amiga
	python3 tools/make_amiga_icon.py $@

clean:
	rm -rf build dist
