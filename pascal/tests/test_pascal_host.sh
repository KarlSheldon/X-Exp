#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${REPO_ROOT}/build/linux-full"
SYSROOT="${REPO_ROOT}/build/m68k-sysroot"
BPC="${BUILD_DIR}/bpc_host"
OUT="/tmp/pas_host_test"

rm -rf "${OUT}"
mkdir -p "${OUT}/bp7/lib"
ln -s "${REPO_ROOT}/pascal/units" "${OUT}/bp7/units"
ln -s "${REPO_ROOT}/pascal/include" "${OUT}/bp7/include"
cp "${BUILD_DIR}/libbp7rtl_amiga.a" "${BUILD_DIR}/libbp7rtl_posix.a" "${BUILD_DIR}/libbp7sdk_amiga.a" "${BUILD_DIR}/libbp7sdk_posix.a" "${OUT}/bp7/lib/"

COMMON=(
  "--bp7=${OUT}/bp7"
  "--ndk=${BUILD_DIR}/ndk_stage"
  "--sysroot=${SYSROOT}"
  "--as=/usr/bin/m68k-linux-gnu-as"
  "--ld=/usr/bin/m68k-linux-gnu-ld"
  "--elf2hunk=${BUILD_DIR}/elf2hunk"
)

check_magic() {
  local file="$1" exp="$2"
  local got
  got="$(od -An -tx1 -N4 "${file}" | tr -d ' \n')"
  if [[ "${got}" != "${exp}" ]]; then
    echo "FAIL: ${file} magic=${got} expected=${exp}" >&2
    exit 1
  fi
  echo "  OK magic=${got} ${file} ($(stat -c%s "${file}") bytes)"
}

echo "[PASCAL-HOST] Cross-compiling all examples for -Tamiga (Hunk) & -Tposix (ELF32)..."
for ex in hello_bp7 fpc_modern tv_demo amiga_native blitter_sprite_demo vector_2d_demo engine_3d_demo sound_studio_demo net_sana2_demo arexx_host_demo driver_template library_template print_scan_usb_demo; do
  mode="-Mtp"
  [[ "${ex}" == "fpc_modern" ]] && mode="-Mobjfpc"
  echo "=== ${ex} (-Tamiga) ==="
  "${BPC}" "${COMMON[@]}" "${mode}" -Tamiga "${REPO_ROOT}/pascal/examples/${ex}.pas" -o "${OUT}/${ex}.hunk" 2>&1 | tee "${OUT}/${ex}.amiga.log"
  if grep -q "elf2hunk: warning" "${OUT}/${ex}.amiga.log"; then
    echo "FAIL: elf2hunk warning on ${ex}" >&2
    exit 1
  fi
  check_magic "${OUT}/${ex}.hunk" "000003f3"
  echo "=== ${ex} (-Tposix) ==="
  "${BPC}" "${COMMON[@]}" "${mode}" -Tposix "${REPO_ROOT}/pascal/examples/${ex}.pas" -o "${OUT}/${ex}.elf"
  check_magic "${OUT}/${ex}.elf" "7f454c46"
done

echo "[PASCAL-HOST] Checking clean m68k disassembly sample..."
m68k-linux-gnu-objdump -d "${OUT}/hello_bp7.elf" | grep -E "bp7_alloc_zero|bp7_sqrt|bp7_sstr_concat" | head -n 10 || true

rm -rf "${OUT}"
echo "[PASCAL-HOST] ALL HOST CROSS-COMPILE CHECKS PASSED!"
