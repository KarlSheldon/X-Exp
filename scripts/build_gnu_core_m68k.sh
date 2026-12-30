#!/usr/bin/env bash
# Cross-compile & install ALL GNU Coreutils 9.5 (108/108 programs) + companion
# GNU core CLI utilities (which, time, ed, bc/dc, less, ncurses clear/tput/tset/reset)
# for MC68060 AmigaOS68k POSIX sysroot.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SYSROOT="${REPO_ROOT}/build/m68k-sysroot"
SRC_DIR="/tmp/gnu_src"
BLD_DIR="/tmp/gnu_build"
CC_M68K="m68k-linux-gnu-gcc"
STRIP_M68K="m68k-linux-gnu-strip"
HOST_TRIPLET="$(gcc -dumpmachine)"
NPROC="$(nproc)"

COMMON_CFLAGS="-m68060 -O2 --sysroot=${SYSROOT}"
COMMON_LDFLAGS="--sysroot=${SYSROOT} -L${SYSROOT}/usr/lib -L${SYSROOT}/lib -Wl,-rpath-link,${SYSROOT}/lib -Wl,-rpath-link,${SYSROOT}/usr/lib"

mkdir -p "${SRC_DIR}" "${BLD_DIR}" "${SYSROOT}/usr/bin" "${SYSROOT}/bin"

fetch() {
    local url="$1"
    local out="${SRC_DIR}/$(basename "${url}")"
    if [[ ! -s "${out}" ]]; then
        echo "[fetch] ${url}" >&2
        curl -fL --retry 3 -o "${out}" "${url}" >&2
    fi
    echo "${out}"
}

strip_bin() {
    local p="$1"
    if [[ -f "${p}" && ! -L "${p}" ]]; then
        "${STRIP_M68K}" --strip-unneeded "${p}" || true
    fi
}

# 1. GNU Coreutils 9.5 (108/108 including arch, hostname, ginstall)
echo "=== [1/7] GNU Coreutils 9.5 (all 108 programs) ==="
if [[ "${FORCE_COREUTILS:-0}" != "1" && -f "${SYSROOT}/usr/bin/coreutils" && -L "${SYSROOT}/usr/bin/arch" && -L "${SYSROOT}/usr/bin/hostname" && -L "${SYSROOT}/usr/bin/ginstall" ]]; then
    echo "[skip] Coreutils 9.5 already installed with arch, hostname, ginstall (set FORCE_COREUTILS=1 to rebuild)"
else
CU_SRC="${SRC_DIR}/coreutils-9.5"
if [[ ! -d "${CU_SRC}" ]]; then
    CU_TAR="$(fetch https://ftp.gnu.org/gnu/coreutils/coreutils-9.5.tar.xz)"
    tar -xf "${CU_TAR}" -C "${SRC_DIR}"
fi
CU_BLD="${BLD_DIR}/coreutils-9.5"
rm -rf "${CU_BLD}" && mkdir -p "${CU_BLD}"
pushd "${CU_BLD}" >/dev/null
FORCE_UNSAFE_CONFIGURE=1 \
CC="${CC_M68K}" \
CFLAGS="${COMMON_CFLAGS}" \
LDFLAGS="${COMMON_LDFLAGS}" \
fu_cv_sys_stat_statfs2_bsize=yes \
gl_cv_func_working_mkstemp=yes \
gl_cv_func_working_utimes=yes \
ac_cv_func_malloc_0_nonnull=yes \
ac_cv_func_realloc_0_nonnull=yes \
ac_cv_func_calloc_0_nonnull=yes \
"${CU_SRC}/configure" \
    --host=m68k-linux-gnu \
    --build="${HOST_TRIPLET}" \
    --prefix=/usr \
    --enable-single-binary=symlinks \
    --enable-install-program=arch,hostname \
    --disable-nls \
    --without-selinux \
    --without-gmp \
    --without-openssl \
    --disable-acl \
    --disable-xattr \
    --disable-libcap
make -j"${NPROC}"
STAGE_CU="${BLD_DIR}/stage_coreutils"
rm -rf "${STAGE_CU}" && mkdir -p "${STAGE_CU}"
make DESTDIR="${STAGE_CU}" install-exec
cp -a "${STAGE_CU}/usr/bin/." "${SYSROOT}/usr/bin/"
if [[ -d "${STAGE_CU}/usr/libexec/coreutils" ]]; then
    mkdir -p "${SYSROOT}/usr/libexec/coreutils"
    cp -a "${STAGE_CU}/usr/libexec/coreutils/." "${SYSROOT}/usr/libexec/coreutils/"
    if [[ -f "${SYSROOT}/usr/libexec/coreutils/libstdbuf.so" ]]; then
        strip_bin "${SYSROOT}/usr/libexec/coreutils/libstdbuf.so"
    fi
fi
strip_bin "${SYSROOT}/usr/bin/coreutils"
# Ensure ginstall symlink exists alongside install
ln -sf coreutils "${SYSROOT}/usr/bin/ginstall"
popd >/dev/null
fi

# 2. GNU which 2.21
echo "=== [2/7] GNU which 2.21 ==="
WH_TAR="$(fetch https://ftp.gnu.org/gnu/which/which-2.21.tar.gz)"
rm -rf "${SRC_DIR}/which-2.21" "${BLD_DIR}/which-2.21"
tar -xf "${WH_TAR}" -C "${SRC_DIR}"
mkdir -p "${BLD_DIR}/which-2.21"
pushd "${BLD_DIR}/which-2.21" >/dev/null
CC="${CC_M68K}" CFLAGS="${COMMON_CFLAGS}" LDFLAGS="${COMMON_LDFLAGS}" \
"${SRC_DIR}/which-2.21/configure" --host=m68k-linux-gnu --build="${HOST_TRIPLET}" --prefix=/usr
make -j"${NPROC}"
cp -f which "${SYSROOT}/usr/bin/which"
strip_bin "${SYSROOT}/usr/bin/which"
popd >/dev/null

# 3. GNU time 1.9
echo "=== [3/7] GNU time 1.9 ==="
TM_TAR="$(fetch https://ftp.gnu.org/gnu/time/time-1.9.tar.gz)"
rm -rf "${SRC_DIR}/time-1.9" "${BLD_DIR}/time-1.9"
tar -xf "${TM_TAR}" -C "${SRC_DIR}"
mkdir -p "${BLD_DIR}/time-1.9"
pushd "${BLD_DIR}/time-1.9" >/dev/null
CC="${CC_M68K}" CFLAGS="${COMMON_CFLAGS}" LDFLAGS="${COMMON_LDFLAGS}" \
ac_cv_func_malloc_0_nonnull=yes \
"${SRC_DIR}/time-1.9/configure" --host=m68k-linux-gnu --build="${HOST_TRIPLET}" --prefix=/usr
make -j"${NPROC}"
cp -f time "${SYSROOT}/usr/bin/time"
strip_bin "${SYSROOT}/usr/bin/time"
popd >/dev/null

# 4. GNU ed 1.20.2
echo "=== [4/7] GNU ed 1.20.2 ==="
if ! command -v lzip >/dev/null 2>&1; then
    echo "[deps] Installing lzip for ed-1.20.2.tar.lz"
    sudo apt-get update -qq && sudo apt-get install -y -qq lzip
fi
ED_TAR="$(fetch https://ftp.gnu.org/gnu/ed/ed-1.20.2.tar.lz)"
rm -rf "${SRC_DIR}/ed-1.20.2" "${BLD_DIR}/ed-1.20.2"
lzip -dc "${ED_TAR}" | tar -xf - -C "${SRC_DIR}"
mkdir -p "${BLD_DIR}/ed-1.20.2"
pushd "${BLD_DIR}/ed-1.20.2" >/dev/null
"${SRC_DIR}/ed-1.20.2/configure" \
    --prefix=/usr \
    CC="${CC_M68K}" \
    CFLAGS="${COMMON_CFLAGS}" \
    LDFLAGS="${COMMON_LDFLAGS}"
make -j"${NPROC}" ed red
cp -f ed "${SYSROOT}/usr/bin/ed"
cp -f red "${SYSROOT}/usr/bin/red"
strip_bin "${SYSROOT}/usr/bin/ed"
strip_bin "${SYSROOT}/usr/bin/red"
popd >/dev/null

# 5. GNU bc 1.07.1 (bc + dc; host fbc generates libmath.h)
echo "=== [5/7] GNU bc 1.07.1 (bc + dc) ==="
if ! command -v ed >/dev/null 2>&1; then
    echo "[deps] Installing host ed for bc fix-libmath_h"
    sudo apt-get update -qq && sudo apt-get install -y -qq ed
fi
BC_TAR="$(fetch https://ftp.gnu.org/gnu/bc/bc-1.07.1.tar.gz)"
rm -rf "${SRC_DIR}/bc-1.07.1" "${BLD_DIR}/bc-host" "${BLD_DIR}/bc-m68k"
tar -xf "${BC_TAR}" -C "${SRC_DIR}"
mkdir -p "${BLD_DIR}/bc-host" "${BLD_DIR}/bc-m68k"
pushd "${BLD_DIR}/bc-host" >/dev/null
"${SRC_DIR}/bc-1.07.1/configure" --prefix=/usr
make -j"${NPROC}"
popd >/dev/null
pushd "${BLD_DIR}/bc-m68k" >/dev/null
CC="${CC_M68K}" CFLAGS="${COMMON_CFLAGS}" LDFLAGS="${COMMON_LDFLAGS}" \
"${SRC_DIR}/bc-1.07.1/configure" --host=m68k-linux-gnu --build="${HOST_TRIPLET}" --prefix=/usr --without-readline
make -C lib -j"${NPROC}"
make -C dc -j"${NPROC}"
mkdir -p bc
cp -f "${BLD_DIR}/bc-host/bc/libmath.h" bc/libmath.h
make -C bc -o libmath.h -j"${NPROC}" bc
cp -f bc/bc "${SYSROOT}/usr/bin/bc"
cp -f dc/dc "${SYSROOT}/usr/bin/dc"
strip_bin "${SYSROOT}/usr/bin/bc"
strip_bin "${SYSROOT}/usr/bin/dc"
popd >/dev/null

# 6. GNU less 661 (linked against existing libncursesw)
echo "=== [6/7] GNU less 661 ==="
LS_TAR="$(fetch https://ftp.gnu.org/gnu/less/less-661.tar.gz)"
rm -rf "${SRC_DIR}/less-661" "${BLD_DIR}/less-661"
tar -xf "${LS_TAR}" -C "${SRC_DIR}"
mkdir -p "${BLD_DIR}/less-661"
pushd "${BLD_DIR}/less-661" >/dev/null
CC="${CC_M68K}" \
CFLAGS="${COMMON_CFLAGS} -I${SYSROOT}/usr/include/ncursesw" \
LDFLAGS="${COMMON_LDFLAGS}" \
LIBS="-lncursesw" \
ac_cv_lib_ncursesw_tgetent=yes \
ac_cv_func_malloc_0_nonnull=yes \
"${SRC_DIR}/less-661/configure" \
    --host=m68k-linux-gnu \
    --build="${HOST_TRIPLET}" \
    --prefix=/usr \
    --with-regex=posix
make -j"${NPROC}" less lessecho lesskey
for b in less lessecho lesskey; do
    cp -f "${b}" "${SYSROOT}/usr/bin/${b}"
    strip_bin "${SYSROOT}/usr/bin/${b}"
done
popd >/dev/null

# 7. GNU ncurses 6.5 progs (clear, tput, tset, reset)
echo "=== [7/7] GNU ncurses 6.5 progs (clear, tput, tset, reset) ==="
NC_SRC="${SRC_DIR}/ncurses-6.5"
if [[ ! -d "${NC_SRC}" ]]; then
    NC_TAR="$(fetch https://ftp.gnu.org/gnu/ncurses/ncurses-6.5.tar.gz)"
    tar -xf "${NC_TAR}" -C "${SRC_DIR}"
fi
NC_BLD="${BLD_DIR}/ncurses-progs"
rm -rf "${NC_BLD}" && mkdir -p "${NC_BLD}"
pushd "${NC_BLD}" >/dev/null
CC="${CC_M68K}" \
CFLAGS="${COMMON_CFLAGS}" \
LDFLAGS="${COMMON_LDFLAGS}" \
BUILD_CC="gcc" \
"${NC_SRC}/configure" \
    --host=m68k-linux-gnu \
    --build="${HOST_TRIPLET}" \
    --prefix=/usr \
    --with-shared \
    --without-normal \
    --without-debug \
    --enable-widec \
    --without-ada \
    --without-cxx \
    --without-cxx-binding \
    --without-manpages \
    --without-tests \
    --without-db-install \
    --disable-stripping \
    --with-fallbacks=vt100,xterm,xterm-256color,ansi
make -C include -j"${NPROC}"
make -C ncurses -j"${NPROC}"
make -C progs -j"${NPROC}" clear tput tset
for b in clear tput tset; do
    cp -f "progs/${b}" "${SYSROOT}/usr/bin/${b}"
    strip_bin "${SYSROOT}/usr/bin/${b}"
done
ln -sf tset "${SYSROOT}/usr/bin/reset"
mkdir -p "${SYSROOT}/lib" "${SYSROOT}/usr/lib"
cp -f "lib/libncursesw.so.6.5" "${SYSROOT}/lib/libncursesw.so.6.5"
strip_bin "${SYSROOT}/lib/libncursesw.so.6.5"
ln -sf libncursesw.so.6.5 "${SYSROOT}/lib/libncursesw.so.6"
ln -sf libncursesw.so.6 "${SYSROOT}/lib/libncursesw.so"
ln -sf ../../lib/libncursesw.so.6.5 "${SYSROOT}/usr/lib/libncursesw.so.6.5"
ln -sf libncursesw.so.6.5 "${SYSROOT}/usr/lib/libncursesw.so.6"
ln -sf libncursesw.so.6 "${SYSROOT}/usr/lib/libncursesw.so"
popd >/dev/null

# Standard /bin symlinks
echo "=== Installing /bin symlinks ==="
for b in arch hostname ls rmdir touch date sleep sync kill df stty clear which less tar gzip gunzip zcat bzip2 bunzip2 bzcat; do
    if [[ -e "${SYSROOT}/usr/bin/${b}" && ! -e "${SYSROOT}/bin/${b}" ]]; then
        ln -sf "../usr/bin/${b}" "${SYSROOT}/bin/${b}"
    fi
done

# Verify all 108 coreutils symlinks + companion binaries
echo "=== Verification ==="
CU_LIST=(
    "[" arch b2sum base32 base64 basename basenc cat chcon chgrp chmod chown
    chroot cksum comm cp csplit cut date dd df dir dircolors dirname du echo
    env expand expr factor false fmt fold ginstall groups head hostid hostname
    id join kill link ln logname ls md5sum mkdir mkfifo mknod mktemp mv nice
    nl nohup nproc numfmt od paste pathchk pinky pr printenv printf ptx pwd
    readlink realpath rm rmdir runcon seq sha1sum sha224sum sha256sum sha384sum
    sha512sum shred shuf sleep sort split stat stdbuf stty sum sync tac tail
    tee test timeout touch tr true truncate tsort tty uname unexpand uniq
    unlink uptime users vdir wc who whoami yes
)
MISS=0
for x in "${CU_LIST[@]}"; do
    if [[ ! -e "${SYSROOT}/usr/bin/${x}" ]]; then
        echo "MISSING coreutils applet: ${x}"
        MISS=$((MISS + 1))
    fi
done
echo "Coreutils checked: ${#CU_LIST[@]} missing=${MISS}"
if [[ "${MISS}" -ne 0 ]]; then
    exit 1
fi
for b in coreutils which time ed red bc dc less lessecho lesskey clear tput tset; do
    echo "--- ${b} ---"
    file "${SYSROOT}/usr/bin/${b}"
    m68k-linux-gnu-readelf -d "${SYSROOT}/usr/bin/${b}" | grep NEEDED || true
done
echo "[build_gnu_core_m68k] ALL DONE OK"
