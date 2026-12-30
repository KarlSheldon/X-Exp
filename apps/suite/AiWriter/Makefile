# AiWiter 1.0 (Amiga 68060 Word Processor)
# Native AmigaOS 3.1+ MC68060/FPU (toolbar.library v47 / RTG / AGA / WB) + Host builds

CROSS    ?= m68k-amigaos-gcc
HOSTCC   ?= cc

COMMON_WARN := -Wall -Wextra -fno-strict-aliasing
AMIGA_FLAGS := -m68060 -m68881 -O2 -std=c99 $(COMMON_WARN) -D__AMIGA__
HOST_FLAGS  := -O2 -std=c99 -D_DEFAULT_SOURCE $(COMMON_WARN)

CORE_SRC  := src/doc.c src/layout.c src/outline_font.c src/zip_codec.c src/ilbm.c \
             src/io_formats.c src/export_docs.c src/doc_formats.c \
             src/datatypes_import.c src/clipboard.c src/spell.c src/arexx.c \
             src/render.c src/ui.c
AMIGA_SRC := $(CORE_SRC) src/amiga_plat.c src/main.c
HOST_SRC  := $(CORE_SRC) src/host_plat.c src/main.c
TEST_SRC  := $(CORE_SRC) src/host_plat.c tests/test_aiwiter.c

HDRS := src/fw.h src/font_data.h src/outline_font.h src/toolbar_minimal.h src/cgx_minimal.h

.PHONY: all host host-test amiga icon assets clean

all: amiga

host: build/host/aiwiter

build/host/aiwiter: $(HOST_SRC) $(HDRS)
	@mkdir -p build/host
	$(HOSTCC) $(HOST_FLAGS) -Isrc $(HOST_SRC) -lm -o $@

build/host/test_aiwiter: $(TEST_SRC) $(HDRS)
	@mkdir -p build/host
	$(HOSTCC) $(HOST_FLAGS) -Isrc $(TEST_SRC) -lm -o $@

host-test: assets build/host/test_aiwiter
	./build/host/test_aiwiter

amiga: build/amiga/AiWiter

build/amiga/AiWiter: $(AMIGA_SRC) $(HDRS)
	@mkdir -p build/amiga
	$(CROSS) $(AMIGA_FLAGS) -Isrc -noixemul $(AMIGA_SRC) -lamiga -lm -o $@

icon: build/amiga/AiWiter.info

build/amiga/AiWiter.info: tools/make_amiga_icon.py
	@mkdir -p build/amiga support
	python3 tools/make_amiga_icon.py build/amiga/AiWiter.info support

assets:
	@mkdir -p support
	python3 tools/make_support_assets.py support

clean:
	rm -rf build dist support
