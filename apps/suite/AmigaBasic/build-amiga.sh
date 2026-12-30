#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$ROOT_DIR/build/amiga"

echo "==> Cross-compiling AmigaBasic (MC68060 + hardware FPU, RTG/AGA)..."
if command -v m68k-amigaos-gcc >/dev/null 2>&1; then
    make -C "$ROOT_DIR" amiga
else
    docker run --rm \
        -v "$ROOT_DIR:/work" \
        -w /work \
        amigadev/crosstools:m68k-amigaos \
        m68k-amigaos-gcc -m68060 -m68881 -O2 -std=c99 -Wall -Wextra \
        -fno-strict-aliasing \
        -fno-builtin-sin -fno-builtin-cos -fno-builtin-tan \
        -fno-builtin-atan -fno-builtin-exp -fno-builtin-log \
        -fno-builtin-log10 -fno-builtin-pow \
        -D__AMIGA__ -noixemul \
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
        src/ide.c \
        src/amiga_gfx.c \
        src/amiga_sys.c \
        src/main.c \
        -o build/amiga/AmigaBasic -noixemul -lm
    python3 "$ROOT_DIR/tools/make_amiga_icon.py" "$ROOT_DIR/build/amiga/AmigaBasic.info"
fi

echo "==> Built:"
ls -lh "$ROOT_DIR/build/amiga/AmigaBasic" "$ROOT_DIR/build/amiga/AmigaBasic.info"
