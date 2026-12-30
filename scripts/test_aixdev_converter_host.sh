#!/usr/bin/env bash
set -euo pipefail

# Host verification suite for AmI x64 Dev Legacy Amiga C/C++ Converter (amigaconv).
# Tests all 7 legacy toolchains: lattice, sasc, hisoft, stormc, vbcc, maxon, oldgcc.
# Verifies generated artifacts AND cross-compiles every converted C/C++ output
# with m68k-linux-gnu-gcc / m68k-linux-gnu-g++ against NDK headers.

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TMP="$(mktemp -d /tmp/aixconv_test.XXXXXX)"
trap 'rm -rf "$TMP"' EXIT

echo "[amigaconv-test] Building host amigaconv..."
cc -std=gnu11 -O2 -Wall -Wextra -DAMIGACONV_STANDALONE \
    -I"$REPO_ROOT/apps/aixdev" \
    "$REPO_ROOT/apps/aixdev/aixdev_converter.c" \
    -o "$TMP/amigaconv"

NDK_INC="$REPO_ROOT/build/linux-full/ndk_stage/Include_H"
CROSS_CC="m68k-linux-gnu-gcc"
CROSS_CXX="m68k-linux-gnu-g++"

make_case() {
    local tc="$1" marker="$2" ext="$3" code="$4"
    local in_d="$TMP/in_$tc"
    local out_d="$TMP/out_$tc"
    mkdir -p "$in_d"
    echo "$marker" > "$in_d/$(echo "$marker" | cut -d: -f1)"
    # Write marker file properly below
}

run_case() {
    local tc="$1" marker_file="$2" marker_body="$3" src_file="$4" src_body="$5" is_cpp="$6"
    local in_d="$TMP/in_$tc"
    local out_d="$TMP/out_$tc"
    mkdir -p "$in_d"
    printf "%s\n" "$marker_body" > "$in_d/$marker_file"
    printf "%s\n" "$src_body" > "$in_d/$src_file"

    "$TMP/amigaconv" --src "$in_d" --out "$out_d" --name "proj_$tc" >/dev/null

    for req in "amiga_legacy_compat.h" "Makefile" "proj_${tc}.aixproj" "CONVERSION_REPORT.txt" "$src_file"; do
        if [[ ! -f "$out_d/$req" ]]; then
            echo "FAIL [$tc]: missing $req"
            exit 1
        fi
    done

    if [[ "$is_cpp" -eq 1 ]]; then
        "$CROSS_CXX" -m68060 -O2 -c -I"$out_d" -I"$NDK_INC" "$out_d/$src_file" -o "$out_d/test.o"
    else
        "$CROSS_CC" -m68060 -O2 -c -I"$out_d" -I"$NDK_INC" "$out_d/$src_file" -o "$out_d/test.o"
    fi
    echo "  [OK] $tc -> $(grep '^Toolchain:' "$out_d/CONVERSION_REPORT.txt") (cross-compile 0 errors)"
}

# 1. Lattice C
run_case "lattice" "LMKFile" "OBJS = main.o" "main.c" \
'#include <stdio.h>
#include <exec/types.h>
int __saveds __asm add_lat(register __d0 int a, register __d1 int b) { return a + b; }
int main(void) { return add_lat(2, 3) == 5 ? 0 : 1; }' 0

# 2. SAS/C
run_case "sasc" "SCOPTIONS" "CPU=68060" "main.c" \
'#include <stdio.h>
#include <exec/types.h>
#pragma libcall SysBase OldOpenLibrary 198 901
#include <pragmas/exec_pragmas.h>
#include <clib/dos_protos.h>
int __saveds __regargs mul_sas(int a, int b) { return a * b; }
int main(void) { return mul_sas(3, 4) == 12 ? 0 : 1; }' 0

# 3. HiSoft C
run_case "hisoft" "demo.hpr" "HISOFT_PROJECT=1" "main.c" \
'#include <stdio.h>
#include <libraries/dos.h>
int __stdargs hi_fn(int x) { return x + 1; }
int main(void) { return hi_fn(41) == 42 ? 0 : 1; }' 0

# 4. StormC C++
run_case "stormc" "demo.storm" "STORMC=3" "main.cpp" \
'#include <iostream.h>
int __geta4 sc_fn(int x) { return x * 2; }
int main() { return sc_fn(21) == 42 ? 0 : 1; }' 1

# 5. VBCC
run_case "vbcc" "Makefile" "CC = vc +aos68k" "main.c" \
'#include <stdio.h>
int vb_fn(__reg("d0") int a, __reg("d1") int b) { return a - b; }
int main(void) { return vb_fn(10, 3) == 7 ? 0 : 1; }' 0

# 6. Maxon C++
run_case "maxon" "demo.mcp" "MAXON_CPP=4" "main.cpp" \
'#include <iostream.h>
int __stdcall mx_fn(register __a0 int *p) { return *p; }
int main() { int v = 7; return mx_fn(&v) == 7 ? 0 : 1; }' 1

# 7. Older Amiga GCC 2.95 (-noixemul)
run_case "oldgcc" "Makefile" "CFLAGS = -noixemul -m68020" "main.c" \
'#include <stdio.h>
__inline int og_fn(int a) { return a + a; }
int main(void) { return og_fn(6) == 12 ? 0 : 1; }' 0

echo "[amigaconv-test] ALL 7/7 LEGACY TOOLCHAINS PASSED!"
