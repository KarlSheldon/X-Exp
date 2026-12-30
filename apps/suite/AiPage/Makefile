# AiPage 2.0 (Amiga 68060 Desktop Publishing — Professional Page 2 Inspired)
# Native AmigaOS 3.1+ MC68060/FPU (toolbar.library v47 / RTG / AGA / WB) + Host builds

CROSS    ?= m68k-amigaos-gcc
HOSTCC   ?= cc

COMMON_WARN := -Wall -Wextra -fno-strict-aliasing
AMIGA_FLAGS := -m68060 -m68881 -O2 -std=c99 $(COMMON_WARN) -D__AMIGA__
HOST_FLAGS  := -O2 -std=c99 -D_DEFAULT_SOURCE $(COMMON_WARN)

CORE_SRC  := src/doc.c src/outline_font.c src/zip_codec.c src/ilbm.c \
             src/io_aipg.c src/export_pdf.c src/export_word.c \
             src/datatypes_io.c src/clipboard.c src/spell.c src/arexx.c \
             src/render.c src/ui.c
AMIGA_SRC := $(CORE_SRC) src/amiga_plat.c src/main.c
HOST_SRC  := $(CORE_SRC) src/host_plat.c src/main.c
TEST_SRC  := $(CORE_SRC) src/host_plat.c tests/test_aipage.c

HDRS := src/ap.h src/fw.h src/font_data.h src/outline_font.h src/toolbar_minimal.h src/cgx_minimal.h

.PHONY: all host host-test amiga icon assets clean

all: amiga

host: build/host/aipage

build/host/aipage: $(HOST_SRC) $(HDRS)
	@mkdir -p build/host
	$(HOSTCC) $(HOST_FLAGS) -Isrc $(HOST_SRC) -lm -o $@

build/host/test_aipage: $(TEST_SRC) $(HDRS)
	@mkdir -p build/host
	$(HOSTCC) $(HOST_FLAGS) -Isrc $(TEST_SRC) -lm -o $@

host-test: assets build/host/test_aipage
	./build/host/test_aipage

amiga: build/amiga/AiPage

build/amiga/AiPage: $(AMIGA_SRC) $(HDRS)
	@mkdir -p build/amiga
	$(CROSS) $(AMIGA_FLAGS) -Isrc -noixemul $(AMIGA_SRC) -lm -o $@

icon: build/amiga/AiPage.info

build/amiga/AiPage.info: tools/make_amiga_icon.py
	@mkdir -p build/amiga support
	python3 tools/make_amiga_icon.py build/amiga/AiPage.info support

assets:
	@mkdir -p support
	python3 tools/make_support_assets.py support

clean:
	rm -rf build dist support
