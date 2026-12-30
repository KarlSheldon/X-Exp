#!/usr/bin/env bash
set -euo pipefail

# MSVC C11 / VLA / portability compatibility check for all 6 vs2022-msvc-host
# targets + host_ukernel/include/bootinfo.h.

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_ROOT"

COMMON_FLAGS=(
  -std=c11
  -fms-compatibility
  -fms-extensions
  -Wvla
  -Werror=vla
  -Werror=implicit-function-declaration
  -Wall
  -Wextra
  -Wno-unused-parameter
  -Wno-sign-compare
  -Werror
  -fsyntax-only
)

echo "[MSVC-COMPAT] Checking C11 + MS compatibility + zero VLAs across all 6 host targets..."

CPU_SRCS=(
  cpu_m68060/core/cpu_060.c
  cpu_m68060/fpu/fpu_soft80.c
  cpu_m68060/fpu/fline_060.c
  cpu_m68060/mmu/mmu_060.c
  cpu_m68060/jit/jit_x86_64.c
  cpu_m68060/chipset/amiga_chipset_hle.c
  host_ukernel/drivers/gpu_hw_common.c
  tests/cpu_m68060/test_m68060.c
  tests/cpu_m68060/test_m68060_jit.c
  tests/cpu_m68060/test_chipset_hle.c
  tests/cpu_m68060/run_68060_host.c
)
FS_SRCS=(
  filesystems/partition/part_engine.c
  filesystems/pfs3/pfs3_fs.c
  filesystems/amigafs/amigafs.c
  filesystems/modules/fat_fs.c
  filesystems/modules/ext_fs.c
  filesystems/modules/exfat_fs.c
  filesystems/modules/ntfs_fs.c
  filesystems/modules/hfsplus_fs.c
  filesystems/modules/other_fs.c
  tests/filesystems/fs_host_tool.c
)
WB_SRCS=(
  kickstart/libs/utility_lib.c
  kickstart/libs/keymap_locale_lib.c
  kickstart/libs/iffparse_lib.c
  kickstart/libs/icon_lib.c
  kickstart/libs/font_amiga_bullet.c
  kickstart/libs/font_ttf_otf.c
  kickstart/libs/graphics_layers.c
  m68k_kernel/gui/gels_bobs_engine.c
  m68k_kernel/gui/gfx_screen_sprite_engine.c
  m68k_kernel/gui/iconset_engine.c
  m68k_kernel/rtg/rtg_cgx_p96.c
  m68k_kernel/audio/ahi_device.c
  m68k_kernel/midi/midi_subsystem.c
  kickstart/libs/printer_pdf.c
  m68k_kernel/printer/printer_vendors.c
  m68k_kernel/scanner/dt_pic_encoders.c
  m68k_kernel/scanner/scanner_vendors.c
  kickstart/libs/datatypes_lib.c
  kickstart/libs/datatypes_web.c
  kickstart/libs/dt_retro_platforms.c
  kickstart/libs/dt_pc_unix_platforms.c
  kickstart/libs/dt_audio_codecs.c
  kickstart/libs/dt_video_codecs.c
  kickstart/libs/dt_archive_codecs.c
  filesystems/modules/dt_diskimage.c
  kickstart/libs/commodities_lib.c
  kickstart/libs/amigaguide_lib.c
  kickstart/libs/math_libs.c
  kickstart/libs/boopsi_core.c
  kickstart/libs/mui_core.c
  kickstart/libs/mui_layout_draw.c
  kickstart/libs/mui_widgets.c
  kickstart/libs/mui_lists.c
  kickstart/libs/mui_mcc.c
  kickstart/libs/ext_compat_libs.c
  kickstart/libs/reaction_classes.c
  kickstart/libs/narrator_synth.c
  workbench/prefs/wb_prefs_iff.c
  tests/workbench/test_workbench_subsystems.c
)
NET_SRCS=(
  m68k_kernel/net/tcpip_stack.c
  tests/net/test_tcpip_stack.c
)
NDK_SRCS=(
  ndk/tools/elf2hunk.c
  ndk/tools/flexcat.c
)

FAIL=0
check_group() {
  local label="$1"
  shift
  local flags=()
  while [[ "$1" != "--" ]]; do
    flags+=("$1")
    shift
  done
  shift
  for src in "$@"; do
    echo "  [$label] $src"
    if ! clang "${COMMON_FLAGS[@]}" "${flags[@]}" "$src"; then
      echo "FAIL: clang MSVC compat check failed for $src" >&2
      FAIL=1
    fi
  done
}

check_group "CPU" -Icpu_m68060/include -Ihost_ukernel/include -D_FILE_OFFSET_BITS=64 -- "${CPU_SRCS[@]}"
check_group "FS"  -Ifilesystems/include -D_FILE_OFFSET_BITS=64 -- "${FS_SRCS[@]}"
check_group "WB"  -Ikickstart/include -Iworkbench/include -Ifilesystems/include -- "${WB_SRCS[@]}"
check_group "NET" -Im68k_kernel/include -DK68_NET_HOST_TEST -- "${NET_SRCS[@]}"
check_group "WIFI" -Ihost_ukernel/include -DWPA2_HOST_TEST -DWIFI_HOST_TEST -- \
  host_ukernel/drivers/wpa2.c \
  host_ukernel/drivers/wifi_drivers.c \
  tests/net/test_wifi_wpa.c
check_group "AIXASM" -Iapps/aixasm -Icpu_m68060/include -- \
  apps/aixasm/aixasm_syntax.c \
  apps/aixasm/aixasm_hunk.c \
  apps/aixasm/aixasm_asm.c \
  apps/aixasm/aixasm_disasm.c \
  apps/aixasm/aixasm_dbg.c \
  apps/aixasm/aixasm_mon.c \
  apps/aixasm/aixasm_gemini.c \
  tests/aixasm/test_aixasm.c
check_group "NDK" -D_CRT_SECURE_NO_WARNINGS -- "${NDK_SRCS[@]}"

echo "  [HDR] host_ukernel/include/bootinfo.h"
if ! clang "${COMMON_FLAGS[@]}" -x c - -Ihost_ukernel/include <<<'#include "bootinfo.h"'; then
  echo "FAIL: bootinfo.h MSVC compat check failed" >&2
  FAIL=1
fi

echo "[MSVC-COMPAT] Running static portability audits..."

python3 - <<'PY'
import pathlib, re, sys

fail = 0

# 1. bootinfo.h: zero raw __attribute__((packed)) outside PACKED_ATTR macro definition
bi_lines = pathlib.Path("host_ukernel/include/bootinfo.h").read_text().splitlines()
for i, line in enumerate(bi_lines, 1):
    if "__attribute__" in line and "#define PACKED_ATTR" not in line:
        print(f"FAIL: raw __attribute__ in bootinfo.h:{i}: {line}", file=sys.stderr)
        fail = 1

host_files = [
    "cpu_m68060/core/cpu_060.c",
    "cpu_m68060/fpu/fpu_soft80.c",
    "cpu_m68060/fpu/fline_060.c",
    "cpu_m68060/mmu/mmu_060.c",
    "cpu_m68060/jit/jit_x86_64.c",
    "tests/cpu_m68060/test_m68060.c",
    "tests/cpu_m68060/test_m68060_jit.c",
    "tests/cpu_m68060/run_68060_host.c",
    "filesystems/partition/part_engine.c",
    "filesystems/pfs3/pfs3_fs.c",
    "filesystems/amigafs/amigafs.c",
    "filesystems/modules/fat_fs.c",
    "filesystems/modules/ext_fs.c",
    "filesystems/modules/exfat_fs.c",
    "filesystems/modules/ntfs_fs.c",
    "filesystems/modules/hfsplus_fs.c",
    "filesystems/modules/other_fs.c",
    "tests/filesystems/fs_host_tool.c",
    "kickstart/libs/utility_lib.c",
    "kickstart/libs/keymap_locale_lib.c",
    "kickstart/libs/iffparse_lib.c",
    "kickstart/libs/icon_lib.c",
    "kickstart/libs/font_amiga_bullet.c",
    "kickstart/libs/font_ttf_otf.c",
    "kickstart/libs/graphics_layers.c",
    "m68k_kernel/rtg/rtg_cgx_p96.c",
    "m68k_kernel/audio/ahi_device.c",
    "m68k_kernel/midi/midi_subsystem.c",
    "kickstart/libs/printer_pdf.c",
    "m68k_kernel/printer/printer_vendors.c",
    "m68k_kernel/scanner/dt_pic_encoders.c",
    "m68k_kernel/scanner/scanner_vendors.c",
    "kickstart/libs/datatypes_lib.c",
    "kickstart/libs/datatypes_web.c",
    "kickstart/libs/dt_retro_platforms.c",
    "kickstart/libs/dt_pc_unix_platforms.c",
    "kickstart/libs/dt_audio_codecs.c",
    "kickstart/libs/dt_video_codecs.c",
    "kickstart/libs/dt_archive_codecs.c",
    "kickstart/libs/commodities_lib.c",
    "kickstart/libs/amigaguide_lib.c",
    "kickstart/libs/math_libs.c",
    "kickstart/libs/boopsi_core.c",
    "kickstart/libs/mui_core.c",
    "kickstart/libs/mui_layout_draw.c",
    "kickstart/libs/mui_widgets.c",
    "kickstart/libs/mui_lists.c",
    "kickstart/libs/mui_mcc.c",
    "kickstart/libs/ext_compat_libs.c",
    "kickstart/libs/reaction_classes.c",
    "m68k_kernel/gui/gels_bobs_engine.c",
    "m68k_kernel/gui/gfx_screen_sprite_engine.c",
    "host_ukernel/drivers/gpu_hw_common.c",
    "workbench/prefs/wb_prefs_iff.c",
    "tests/workbench/test_workbench_subsystems.c",
    "m68k_kernel/net/tcpip_stack.c",
    "tests/net/test_tcpip_stack.c",
    "ndk/tools/elf2hunk.c",
    "ndk/tools/flexcat.c",
]

# 2. Zero __attribute__ in any host target source file
for f in host_files:
    for i, line in enumerate(pathlib.Path(f).read_text().splitlines(), 1):
        if "__attribute__" in line:
            print(f"FAIL: __attribute__ in host source {f}:{i}: {line}", file=sys.stderr)
            fail = 1

# 3. Zero unguarded POSIX-only tokens outside #if defined(_WIN32)...#else...#endif
posix_pat = re.compile(r"\b(clock_gettime|fseeko|ftello|ftruncate|strcasecmp)\b|<(unistd|dirent)\.h>")
win_if_pat = re.compile(r"^\s*#\s*if(?:def\s+_WIN32|.*defined\s*\(\s*_WIN32\s*\)|.*defined\s*\(\s*_MSC_VER\s*\))")
for f in host_files:
    stack = []  # entries: (is_win_guard, in_else)
    for i, line in enumerate(pathlib.Path(f).read_text().splitlines(), 1):
        s = line.strip()
        if re.match(r"^#\s*if", s):
            stack.append([bool(win_if_pat.match(s)), False])
            continue
        if re.match(r"^#\s*elif\b", s):
            if stack:
                stack[-1][0] = bool(win_if_pat.match(s))
                stack[-1][1] = False
            continue
        if re.match(r"^#\s*else\b", s):
            if stack:
                stack[-1][1] = True
            continue
        if re.match(r"^#\s*endif\b", s):
            if stack:
                stack.pop()
            continue
        in_posix_guard = any(is_w and in_e for is_w, in_e in stack)
        if not in_posix_guard and posix_pat.search(line):
            print(f"FAIL: unguarded POSIX API in {f}:{i}: {line}", file=sys.stderr)
            fail = 1

# 4. Verify all 8 add_test() entries in CMakeLists.txt are outside if(UNIX)
cmake_lines = pathlib.Path("CMakeLists.txt").read_text().splitlines()
if_stack = []
test_count = 0
for i, line in enumerate(cmake_lines, 1):
    s = line.strip()
    if re.match(r"^if\s*\(", s):
        if_stack.append(bool(re.match(r"^if\s*\(\s*UNIX\s*\)", s)))
    elif re.match(r"^endif\s*\(", s):
        if if_stack:
            if_stack.pop()
    if s.startswith("add_test("):
        test_count += 1
        if any(if_stack):
            print(f"FAIL: add_test inside if(UNIX) at CMakeLists.txt:{i}: {line}", file=sys.stderr)
            fail = 1
if test_count != 8:
    print(f"FAIL: expected 8 add_test() entries in CMakeLists.txt, found {test_count}", file=sys.stderr)
    fail = 1

if fail:
    sys.exit(1)
print(f"[MSVC-COMPAT] Static audits PASSED (0 __attribute__, 0 unguarded POSIX APIs, {test_count}/8 add_test outside if(UNIX))")
PY

if [[ "$FAIL" -ne 0 ]]; then
  exit 1
fi
echo "[MSVC-COMPAT] ALL CHECKS PASSED!"
