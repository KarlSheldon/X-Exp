# AiSheet 1.0 (Amiga 68060 Final Calc-inspired Spreadsheet)
# Native AmigaOS 3.1+ MC68060/FPU (toolbar.library v47 / RTG / AGA / WB) + Host builds

CROSS    ?= m68k-amigaos-gcc
HOSTCC   ?= cc

COMMON_WARN := -Wall -Wextra -fno-strict-aliasing
AMIGA_FLAGS := -m68060 -m68881 -O2 -std=c99 $(COMMON_WARN) -D__AMIGA__
HOST_FLAGS  := -O2 -std=c99 -D_DEFAULT_SOURCE $(COMMON_WARN)

CORE_SRC  := src/sheet.c src/formula.c src/font_engine.c src/ilbm.c \
             src/io_formats.c src/export_pdf.c src/render.c src/ui.c
AMIGA_SRC := $(CORE_SRC) src/amiga_plat.c src/main.c
HOST_SRC  := $(CORE_SRC) src/host_plat.c src/main.c
TEST_SRC  := $(CORE_SRC) src/host_plat.c tests/test_aisheet.c

HDRS := src/aisheet.h src/font_data.h src/font_engine.h src/toolbar_minimal.h src/cgx_minimal.h

.PHONY: all host host-test amiga icon assets clean

all: amiga

host: build/host/aisheet

build/host/aisheet: $(HOST_SRC) $(HDRS)
	@mkdir -p build/host
	$(HOSTCC) $(HOST_FLAGS) -Isrc $(HOST_SRC) -lm -o $@

build/host/test_aisheet: $(TEST_SRC) $(HDRS)
	@mkdir -p build/host
	$(HOSTCC) $(HOST_FLAGS) -Isrc $(TEST_SRC) -lm -o $@

host-test: assets build/host/test_aisheet
	./build/host/test_aisheet

amiga: build/amiga/AiSheet

build/amiga/AiSheet: $(AMIGA_SRC) $(HDRS)
	@mkdir -p build/amiga
	$(CROSS) $(AMIGA_FLAGS) -Isrc -noixemul $(AMIGA_SRC) -lm -o $@

icon: build/amiga/AiSheet.info

build/amiga/AiSheet.info: tools/make_amiga_icon.py
	@mkdir -p build/amiga support
	python3 tools/make_amiga_icon.py build/amiga/AiSheet.info support

assets:
	@mkdir -p support
	python3 tools/make_support_assets.py support

clean:
	rm -rf build dist support
