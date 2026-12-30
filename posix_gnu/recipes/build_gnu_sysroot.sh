#!/usr/bin/env bash
set -euo pipefail

# Build upstream GNU glibc 2.39 + compiler dependencies + native MC68060 GNU toolchain
# into build/m68k-sysroot from original official upstream source tarballs.
# Usage:
#   build_gnu_sysroot.sh --glibc-only   (Phase D: glibc 2.39 + Linux UAPI headers)
#   build_gnu_sysroot.sh --all          (Phase D + E: full toolchain + bash/make/coreutils)

MODE="${1:---all}"
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
SYSROOT="${REPO_ROOT}/build/m68k-sysroot"
SRC_DIR="/tmp/gnu_src"
BLD_DIR="/tmp/gnu_bld"
JOBS="$(nproc)"
if [ "${JOBS}" -gt 4 ]; then JOBS=4; fi

mkdir -p "${SYSROOT}" "${SRC_DIR}" "${BLD_DIR}"

HOST_TRIPLET="m68k-linux-gnu"
BUILD_TRIPLET="x86_64-linux-gnu"
CROSS_CC="m68k-linux-gnu-gcc -m68060 -U_TIME_BITS -U_FILE_OFFSET_BITS -U_FORTIFY_SOURCE"
CROSS_CXX="m68k-linux-gnu-g++ -m68060 -U_TIME_BITS -U_FILE_OFFSET_BITS -U_FORTIFY_SOURCE"
SYS_LINK_FLAGS="-B${SYSROOT}/usr/lib -L${SYSROOT}/usr/lib -L${SYSROOT}/lib"
GCC_SYS_CC="${CROSS_CC} --sysroot=${SYSROOT}"
GCC_SYS_CXX="${CROSS_CXX} --sysroot=${SYSROOT}"
SYS_CC="${CROSS_CC} --sysroot=${SYSROOT} ${SYS_LINK_FLAGS} -isystem ${SYSROOT}/usr/include"
SYS_CXX="${CROSS_CXX} --sysroot=${SYSROOT} ${SYS_LINK_FLAGS} -isystem ${SYSROOT}/usr/include"
SYS_CFLAGS="-m68060 -O2 -g0 --sysroot=${SYSROOT} -isystem ${SYSROOT}/usr/include"
SYS_LDFLAGS="--sysroot=${SYSROOT} ${SYS_LINK_FLAGS}"

download_and_extract() {
    local name="$1"
    local url="$2"
    local tarball="${SRC_DIR}/$(basename "${url}")"
    if [ ! -f "${tarball}" ]; then
        echo "[FETCH] ${url}"
        curl -fL --retry 3 --retry-delay 2 -o "${tarball}.part" "${url}"
        mv "${tarball}.part" "${tarball}"
    fi
    if [ ! -d "${SRC_DIR}/${name}" ]; then
        echo "[EXTRACT] ${tarball}"
        case "${tarball}" in
            *.tar.xz)  tar -xJf "${tarball}" -C "${SRC_DIR}" ;;
            *.tar.bz2) tar -xjf "${tarball}" -C "${SRC_DIR}" ;;
            *.tar.gz)  tar -xzf "${tarball}" -C "${SRC_DIR}" ;;
        esac
    fi
}

# 1. Linux m68k UAPI headers
if [ ! -f "${SYSROOT}/.stamp_headers" ]; then
    echo "=== [1/11] Staging Linux m68k UAPI headers ==="
    mkdir -p "${SYSROOT}/usr/include" "${SYSROOT}/lib" "${SYSROOT}/usr/lib" "${SYSROOT}/bin" "${SYSROOT}/usr/bin"
    cp -a /usr/m68k-linux-gnu/include/linux "${SYSROOT}/usr/include/"
    cp -a /usr/m68k-linux-gnu/include/asm "${SYSROOT}/usr/include/"
    cp -a /usr/m68k-linux-gnu/include/asm-generic "${SYSROOT}/usr/include/"
    touch "${SYSROOT}/.stamp_headers"
fi

# 2. Upstream GNU glibc 2.39
if [ ! -f "${SYSROOT}/.stamp_glibc" ]; then
    echo "=== [2/11] Building upstream GNU glibc 2.39 (MC68060) ==="
    download_and_extract "glibc-2.39" "https://ftp.gnu.org/gnu/glibc/glibc-2.39.tar.xz"
    rm -rf "${BLD_DIR}/glibc-2.39"
    mkdir -p "${BLD_DIR}/glibc-2.39"
    (
        cd "${BLD_DIR}/glibc-2.39"
        CC="${CROSS_CC}" \
        CXX="${CROSS_CXX}" \
        CFLAGS="-O2 -g0" \
        CXXFLAGS="-O2 -g0" \
        "${SRC_DIR}/glibc-2.39/configure" \
            --build="${BUILD_TRIPLET}" \
            --host="${HOST_TRIPLET}" \
            --prefix=/usr \
            --with-headers="${SYSROOT}/usr/include" \
            --enable-kernel=4.19 \
            --disable-werror \
            --disable-nscd \
            --disable-profile \
            --disable-build-nscd
        make -j"${JOBS}"
        make install install_root="${SYSROOT}"
    )
    # Normalize dynamic linker/library paths for /lib/ld.so.1 & --sysroot
    for f in ld.so.1 libc.so.6 libm.so.6 libpthread.so.0 libdl.so.2 librt.so.1 libresolv.so.2 libnsl.so.1; do
        if [ ! -e "${SYSROOT}/lib/${f}" ] && [ -e "${SYSROOT}/usr/lib/${f}" ]; then
            cp -a "${SYSROOT}/usr/lib/${f}" "${SYSROOT}/lib/${f}"
        fi
        if [ ! -e "${SYSROOT}/lib/${f}" ] && [ -e "${SYSROOT}/lib/m68k-linux-gnu/${f}" ]; then
            cp -a "${SYSROOT}/lib/m68k-linux-gnu/${f}" "${SYSROOT}/lib/${f}"
        fi
    done
    # Ensure libc.so and libm.so scripts resolve inside sysroot
    for s in "${SYSROOT}/usr/lib/libc.so" "${SYSROOT}/usr/lib/libm.so"; do
        if [ -f "${s}" ]; then
            echo "[INFO] linker script ${s}:"
            cat "${s}"
        fi
    done
    # Strip runtime libs cleanly (keep .o and .a unstripped!)
    m68k-linux-gnu-strip --strip-unneeded "${SYSROOT}/lib/"*.so* 2>/dev/null || true
    chmod 0755 "${SYSROOT}/lib/"*.so* 2>/dev/null || true
    touch "${SYSROOT}/.stamp_glibc"
    echo "[OK] glibc 2.39 installed into ${SYSROOT}"
    ls -lh "${SYSROOT}/lib/ld.so.1" "${SYSROOT}/lib/libc.so.6" "${SYSROOT}/lib/libm.so.6"
fi

if [ "${MODE}" = "--glibc-only" ]; then
    echo "Done (--glibc-only)."
    exit 0
fi

# 3. zlib 1.3.1
if [ ! -f "${SYSROOT}/.stamp_zlib" ]; then
    echo "=== [3/11] Building zlib 1.3.1 (MC68060) ==="
    download_and_extract "zlib-1.3.1" "https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz"
    rm -rf "${BLD_DIR}/zlib-1.3.1"
    cp -a "${SRC_DIR}/zlib-1.3.1" "${BLD_DIR}/zlib-1.3.1"
    (
        cd "${BLD_DIR}/zlib-1.3.1"
        CHOST="${HOST_TRIPLET}" \
        CC="${SYS_CC}" \
        AR="m68k-linux-gnu-ar" \
        RANLIB="m68k-linux-gnu-ranlib" \
        CFLAGS="-m68060 -O2" \
        ./configure --prefix=/usr --static
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    touch "${SYSROOT}/.stamp_zlib"
fi

# 4. GNU GMP 6.3.0
if [ ! -f "${SYSROOT}/.stamp_gmp" ]; then
    echo "=== [4/11] Building GNU GMP 6.3.0 (MC68060) ==="
    download_and_extract "gmp-6.3.0" "https://ftp.gnu.org/gnu/gmp/gmp-6.3.0.tar.xz"
    rm -rf "${BLD_DIR}/gmp-6.3.0"
    mkdir -p "${BLD_DIR}/gmp-6.3.0"
    (
        cd "${BLD_DIR}/gmp-6.3.0"
        PKG_CONFIG=false \
        CC="${SYS_CC}" CXX="${SYS_CXX}" \
        CFLAGS="${SYS_CFLAGS}" LDFLAGS="${SYS_LDFLAGS}" \
        "${SRC_DIR}/gmp-6.3.0/configure" \
            --build="${BUILD_TRIPLET}" --host="${HOST_TRIPLET}" \
            --prefix=/usr --disable-shared --enable-static --disable-assembly
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    rm -f "${SYSROOT}/usr/lib/libgmp.la"
    touch "${SYSROOT}/.stamp_gmp"
fi

# 5. GNU MPFR 4.2.1
if [ ! -f "${SYSROOT}/.stamp_mpfr" ]; then
    echo "=== [5/11] Building GNU MPFR 4.2.1 (MC68060) ==="
    download_and_extract "mpfr-4.2.1" "https://ftp.gnu.org/gnu/mpfr/mpfr-4.2.1.tar.xz"
    rm -rf "${BLD_DIR}/mpfr-4.2.1"
    mkdir -p "${BLD_DIR}/mpfr-4.2.1"
    (
        cd "${BLD_DIR}/mpfr-4.2.1"
        PKG_CONFIG=false \
        CC="${SYS_CC}" CXX="${SYS_CXX}" \
        CFLAGS="${SYS_CFLAGS}" LDFLAGS="${SYS_LDFLAGS}" \
        "${SRC_DIR}/mpfr-4.2.1/configure" \
            --build="${BUILD_TRIPLET}" --host="${HOST_TRIPLET}" \
            --prefix=/usr --with-gmp="${SYSROOT}/usr" \
            --disable-shared --enable-static
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    rm -f "${SYSROOT}/usr/lib/libmpfr.la"
    touch "${SYSROOT}/.stamp_mpfr"
fi

# 6. GNU MPC 1.3.1
if [ ! -f "${SYSROOT}/.stamp_mpc" ]; then
    echo "=== [6/11] Building GNU MPC 1.3.1 (MC68060) ==="
    rm -f "${SYSROOT}/usr/lib/"*.la
    download_and_extract "mpc-1.3.1" "https://ftp.gnu.org/gnu/mpc/mpc-1.3.1.tar.gz"
    rm -rf "${BLD_DIR}/mpc-1.3.1"
    mkdir -p "${BLD_DIR}/mpc-1.3.1"
    (
        cd "${BLD_DIR}/mpc-1.3.1"
        PKG_CONFIG=false \
        CC="${SYS_CC}" CXX="${SYS_CXX}" \
        CFLAGS="${SYS_CFLAGS}" LDFLAGS="${SYS_LDFLAGS}" \
        "${SRC_DIR}/mpc-1.3.1/configure" \
            --build="${BUILD_TRIPLET}" --host="${HOST_TRIPLET}" \
            --prefix=/usr --with-gmp="${SYSROOT}/usr" --with-mpfr="${SYSROOT}/usr" \
            --disable-shared --enable-static
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    rm -f "${SYSROOT}/usr/lib/libmpc.la"
    touch "${SYSROOT}/.stamp_mpc"
fi

# 7. ISL 0.24
if [ ! -f "${SYSROOT}/.stamp_isl" ]; then
    echo "=== [7/11] Building ISL 0.24 (MC68060) ==="
    download_and_extract "isl-0.24" "https://gcc.gnu.org/pub/gcc/infrastructure/isl-0.24.tar.bz2"
    rm -rf "${BLD_DIR}/isl-0.24"
    mkdir -p "${BLD_DIR}/isl-0.24"
    (
        cd "${BLD_DIR}/isl-0.24"
        PKG_CONFIG=false \
        CC="${SYS_CC}" CXX="${SYS_CXX}" \
        CFLAGS="${SYS_CFLAGS}" LDFLAGS="${SYS_LDFLAGS}" \
        "${SRC_DIR}/isl-0.24/configure" \
            --build="${BUILD_TRIPLET}" --host="${HOST_TRIPLET}" \
            --prefix=/usr --with-gmp-prefix="${SYSROOT}/usr" \
            --disable-shared --enable-static
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    rm -f "${SYSROOT}/usr/lib/libisl.la"
    touch "${SYSROOT}/.stamp_isl"
fi

# 8. GNU Binutils 2.42 (native m68k -> m68k)
if [ ! -f "${SYSROOT}/.stamp_binutils" ]; then
    echo "=== [8/11] Building GNU Binutils 2.42 (native MC68060) ==="
    download_and_extract "binutils-2.42" "https://ftp.gnu.org/gnu/binutils/binutils-2.42.tar.xz"
    rm -rf "${BLD_DIR}/binutils-2.42"
    mkdir -p "${BLD_DIR}/binutils-2.42"
    (
        cd "${BLD_DIR}/binutils-2.42"
        PKG_CONFIG=false \
        CC="${SYS_CC}" CXX="${SYS_CXX}" \
        CFLAGS="${SYS_CFLAGS}" CXXFLAGS="${SYS_CFLAGS}" LDFLAGS="${SYS_LDFLAGS}" \
        "${SRC_DIR}/binutils-2.42/configure" \
            --build="${BUILD_TRIPLET}" \
            --host="${HOST_TRIPLET}" \
            --target="${HOST_TRIPLET}" \
            --prefix=/usr \
            --with-sysroot=/ \
            --with-build-sysroot="${SYSROOT}" \
            --disable-nls \
            --disable-werror \
            --disable-gprofng \
            --disable-gdb \
            --disable-sim \
            --without-zstd
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    touch "${SYSROOT}/.stamp_binutils"
fi

# 9. GNU GCC 13.3.0 (native m68k C + C++ + Fortran + libgomp + LTO)
if [ ! -f "${SYSROOT}/.stamp_gcc_full" ]; then
    echo "=== [9/13] Building GNU GCC 13.3.0 (native MC68060 C/C++/Fortran/OpenMP) ==="
    download_and_extract "gcc-13.3.0" "https://ftp.gnu.org/gnu/gcc/gcc-13.3.0/gcc-13.3.0.tar.xz"
    rm -rf "${BLD_DIR}/gcc-13.3.0"
    mkdir -p "${BLD_DIR}/gcc-13.3.0"
    (
        cd "${BLD_DIR}/gcc-13.3.0"
        PKG_CONFIG=false \
        CC_FOR_BUILD="gcc" CXX_FOR_BUILD="g++" \
        CFLAGS_FOR_BUILD="-O2" CXXFLAGS_FOR_BUILD="-O2" LDFLAGS_FOR_BUILD="" \
        CC="${GCC_SYS_CC}" CXX="${GCC_SYS_CXX}" \
        AR="m68k-linux-gnu-ar" RANLIB="m68k-linux-gnu-ranlib" \
        CFLAGS="-O2 -g0" CXXFLAGS="-O2 -g0" LDFLAGS="" \
        CC_FOR_TARGET="${GCC_SYS_CC}" CXX_FOR_TARGET="${GCC_SYS_CXX}" \
        GFORTRAN_FOR_TARGET="m68k-linux-gnu-gfortran -m68060 --sysroot=${SYSROOT}" \
        CFLAGS_FOR_TARGET="-m68060 -O2 -g0" CXXFLAGS_FOR_TARGET="-m68060 -O2 -g0" \
        FCFLAGS_FOR_TARGET="-m68060 -O2 -g0" LDFLAGS_FOR_TARGET="--sysroot=${SYSROOT}" \
        AR_FOR_TARGET="m68k-linux-gnu-ar" \
        AS_FOR_TARGET="m68k-linux-gnu-as" \
        LD_FOR_TARGET="m68k-linux-gnu-ld" \
        RANLIB_FOR_TARGET="m68k-linux-gnu-ranlib" \
        STRIP_FOR_TARGET="m68k-linux-gnu-strip" \
        "${SRC_DIR}/gcc-13.3.0/configure" \
            --build="${BUILD_TRIPLET}" \
            --host="${HOST_TRIPLET}" \
            --target="${HOST_TRIPLET}" \
            --prefix=/usr \
            --with-sysroot=/ \
            --with-build-sysroot="${SYSROOT}" \
            --with-native-system-header-dir=/usr/include \
            --enable-languages=c,c++,fortran \
            --with-cpu=68060 \
            --with-gmp="${SYSROOT}/usr" \
            --with-mpfr="${SYSROOT}/usr" \
            --with-mpc="${SYSROOT}/usr" \
            --with-isl="${SYSROOT}/usr" \
            --with-system-zlib \
            --without-zstd \
            --disable-multilib \
            --disable-nls \
            --disable-bootstrap \
            --disable-libsanitizer \
            --disable-libquadmath \
            --disable-libvtv \
            --enable-libgomp \
            --disable-libitm \
            --disable-libstdcxx-pch \
            --disable-libssp \
            --enable-shared \
            --enable-threads=posix \
            --disable-werror
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    ln -sf gcc "${SYSROOT}/usr/bin/cc"
    mkdir -p "${SYSROOT}/usr/lib/bfd-plugins"
    ln -sf ../../libexec/gcc/m68k-linux-gnu/13.3.0/liblto_plugin.so \
        "${SYSROOT}/usr/lib/bfd-plugins/liblto_plugin.so"
    touch "${SYSROOT}/.stamp_gcc" "${SYSROOT}/.stamp_gcc_full"
fi

# 10. GNU Make 4.4.1
if [ ! -f "${SYSROOT}/.stamp_make" ]; then
    echo "=== [10/11] Building GNU Make 4.4.1 (MC68060) ==="
    download_and_extract "make-4.4.1" "https://ftp.gnu.org/gnu/make/make-4.4.1.tar.gz"
    rm -rf "${BLD_DIR}/make-4.4.1"
    mkdir -p "${BLD_DIR}/make-4.4.1"
    (
        cd "${BLD_DIR}/make-4.4.1"
        CC="${SYS_CC}" CFLAGS="${SYS_CFLAGS}" LDFLAGS="${SYS_LDFLAGS}" \
        "${SRC_DIR}/make-4.4.1/configure" \
            --build="${BUILD_TRIPLET}" --host="${HOST_TRIPLET}" \
            --prefix=/usr --disable-nls --without-guile
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    touch "${SYSROOT}/.stamp_make"
fi

# 11. GNU Bash 5.2.21 + GNU Coreutils 9.5
if [ ! -f "${SYSROOT}/.stamp_bash" ]; then
    echo "=== [11a/11] Building GNU Bash 5.2.21 (MC68060) ==="
    download_and_extract "bash-5.2.21" "https://ftp.gnu.org/gnu/bash/bash-5.2.21.tar.gz"
    rm -rf "${BLD_DIR}/bash-5.2.21"
    mkdir -p "${BLD_DIR}/bash-5.2.21"
    (
        cd "${BLD_DIR}/bash-5.2.21"
        CC="${SYS_CC}" CFLAGS="${SYS_CFLAGS}" LDFLAGS="${SYS_LDFLAGS}" \
        bash_cv_getcwd_malloc=yes \
        "${SRC_DIR}/bash-5.2.21/configure" \
            --build="${BUILD_TRIPLET}" --host="${HOST_TRIPLET}" \
            --prefix=/usr --bindir=/bin --disable-nls --without-bash-malloc
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    ln -sf bash "${SYSROOT}/bin/sh"
    touch "${SYSROOT}/.stamp_bash"
fi

if [ ! -f "${SYSROOT}/.stamp_coreutils" ]; then
    echo "=== [11b/11] Building GNU Coreutils 9.5 (MC68060) ==="
    download_and_extract "coreutils-9.5" "https://ftp.gnu.org/gnu/coreutils/coreutils-9.5.tar.xz"
    rm -rf "${BLD_DIR}/coreutils-9.5"
    mkdir -p "${BLD_DIR}/coreutils-9.5"
    (
        cd "${BLD_DIR}/coreutils-9.5"
        FORCE_UNSAFE_CONFIGURE=1 \
        CC="${SYS_CC}" CFLAGS="${SYS_CFLAGS}" LDFLAGS="${SYS_LDFLAGS}" \
        "${SRC_DIR}/coreutils-9.5/configure" \
            --build="${BUILD_TRIPLET}" --host="${HOST_TRIPLET}" \
            --prefix=/usr --disable-nls --enable-single-binary=symlinks
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    touch "${SYSROOT}/.stamp_coreutils"
fi

# 12a. GNU ncurses 6.5 (static termcap/curses for GDB 14.2)
if [ ! -f "${SYSROOT}/.stamp_ncurses" ]; then
    echo "=== [12a/13] Building GNU ncurses 6.5 (static MC68060) ==="
    download_and_extract "ncurses-6.5" "https://ftp.gnu.org/gnu/ncurses/ncurses-6.5.tar.gz"
    rm -rf "${BLD_DIR}/ncurses-6.5"
    mkdir -p "${BLD_DIR}/ncurses-6.5"
    (
        cd "${BLD_DIR}/ncurses-6.5"
        BUILD_CC="gcc" \
        CC="${SYS_CC}" CXX="${SYS_CXX}" \
        CFLAGS="${SYS_CFLAGS}" CXXFLAGS="${SYS_CFLAGS}" LDFLAGS="${SYS_LDFLAGS}" \
        "${SRC_DIR}/ncurses-6.5/configure" \
            --build="${BUILD_TRIPLET}" --host="${HOST_TRIPLET}" \
            --prefix=/usr --without-shared --with-normal --without-debug \
            --without-cxx-binding --without-ada --without-manpages \
            --without-progs --without-tests --enable-termcap \
            --with-fallbacks=vt100,xterm,dumb
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    if [ -f "${SYSROOT}/usr/lib/libncursesw.a" ] && [ ! -e "${SYSROOT}/usr/lib/libncurses.a" ]; then
        ln -sf libncursesw.a "${SYSROOT}/usr/lib/libncurses.a"
    fi
    ln -sf libncurses.a "${SYSROOT}/usr/lib/libtinfo.a"
    ln -sf libncurses.a "${SYSROOT}/usr/lib/libtermcap.a"
    touch "${SYSROOT}/.stamp_ncurses"
fi

# 12b. 10 Upstream GNU/POSIX Build Utilities
build_gnu_util() {
    local pkg="$1"
    local url="$2"
    local stamp="$3"
    shift 3
    if [ -f "${SYSROOT}/${stamp}" ]; then return 0; fi
    echo "=== [12b/13] Building ${pkg} (MC68060) ==="
    download_and_extract "${pkg}" "${url}"
    rm -rf "${BLD_DIR}/${pkg}"
    mkdir -p "${BLD_DIR}/${pkg}"
    (
        cd "${BLD_DIR}/${pkg}"
        FORCE_UNSAFE_CONFIGURE=1 \
        gl_cv_func_working_mktime=yes \
        ac_cv_func_malloc_0_nonnull=yes \
        ac_cv_func_realloc_0_nonnull=yes \
        CC="${SYS_CC}" CFLAGS="${SYS_CFLAGS}" LDFLAGS="${SYS_LDFLAGS}" \
        "${SRC_DIR}/${pkg}/configure" \
            --build="${BUILD_TRIPLET}" --host="${HOST_TRIPLET}" \
            --prefix=/usr --disable-nls "$@"
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    touch "${SYSROOT}/${stamp}"
}

build_gnu_util "sed-4.9"       "https://ftp.gnu.org/gnu/sed/sed-4.9.tar.xz"             ".stamp_sed"
build_gnu_util "grep-3.11"     "https://ftp.gnu.org/gnu/grep/grep-3.11.tar.xz"          ".stamp_grep"
build_gnu_util "gawk-5.3.0"    "https://ftp.gnu.org/gnu/gawk/gawk-5.3.0.tar.xz"         ".stamp_gawk"
ln -sf gawk "${SYSROOT}/usr/bin/awk"
build_gnu_util "diffutils-3.10" "https://ftp.gnu.org/gnu/diffutils/diffutils-3.10.tar.xz" ".stamp_diffutils"
build_gnu_util "patch-2.7.6"   "https://ftp.gnu.org/gnu/patch/patch-2.7.6.tar.xz"       ".stamp_patch"
build_gnu_util "findutils-4.9.0" "https://ftp.gnu.org/gnu/findutils/findutils-4.9.0.tar.xz" ".stamp_findutils"
build_gnu_util "tar-1.35"      "https://ftp.gnu.org/gnu/tar/tar-1.35.tar.xz"            ".stamp_tar"
build_gnu_util "gzip-1.13"     "https://ftp.gnu.org/gnu/gzip/gzip-1.13.tar.xz"          ".stamp_gzip"
build_gnu_util "m4-1.4.19"     "https://ftp.gnu.org/gnu/m4/m4-1.4.19.tar.xz"            ".stamp_m4"
build_gnu_util "pkgconf-2.2.0" "https://distfiles.ariadne.space/pkgconf/pkgconf-2.2.0.tar.xz" ".stamp_pkgconf" --disable-shared --enable-static
ln -sf pkgconf "${SYSROOT}/usr/bin/pkg-config"

# 13. Native GNU GDB 14.2 (MC68060)
if [ ! -f "${SYSROOT}/.stamp_gdb" ]; then
    echo "=== [13/13] Building native GNU GDB 14.2 (MC68060) ==="
    download_and_extract "gdb-14.2" "https://ftp.gnu.org/gnu/gdb/gdb-14.2.tar.xz"
    rm -rf "${BLD_DIR}/gdb-14.2"
    mkdir -p "${BLD_DIR}/gdb-14.2"
    (
        cd "${BLD_DIR}/gdb-14.2"
        PKG_CONFIG=false \
        bash_cv_wcwidth_broken=no \
        CC="${SYS_CC}" CXX="${SYS_CXX}" \
        CFLAGS="${SYS_CFLAGS}" CXXFLAGS="${SYS_CFLAGS}" LDFLAGS="${SYS_LDFLAGS}" \
        "${SRC_DIR}/gdb-14.2/configure" \
            --build="${BUILD_TRIPLET}" \
            --host="${HOST_TRIPLET}" \
            --target="${HOST_TRIPLET}" \
            --prefix=/usr \
            --with-gmp="${SYSROOT}/usr" \
            --with-mpfr="${SYSROOT}/usr" \
            --with-system-zlib \
            --disable-nls \
            --disable-werror \
            --disable-tui \
            --disable-gdbserver \
            --disable-sim \
            --disable-binutils \
            --disable-gas \
            --disable-ld \
            --disable-gprof \
            --disable-gprofng \
            --without-python \
            --without-guile \
            --without-expat \
            --without-lzma \
            --without-xxhash \
            --without-zstd \
            --without-debuginfod \
            --without-babeltrace \
            --disable-source-highlight \
            --disable-inprocess-agent
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    touch "${SYSROOT}/.stamp_gdb"
fi

# Final pruning, deduplication, stripping, essential gconv/locale, /etc config, and /usr/src/hello sample project
echo "=== Pruning docs/unused data and deduplicating binaries/runtime libs ==="
rm -rf "${SYSROOT}/usr/share/man" "${SYSROOT}/usr/share/info" "${SYSROOT}/usr/share/doc" \
       "${SYSROOT}/usr/share/locale" "${SYSROOT}/usr/share/i18n" \
       "${SYSROOT}/usr/share/gdb/python" "${SYSROOT}/usr/share/gdb/syscalls" \
       "${SYSROOT}/usr/bin/lto-dump" \
       "${SYSROOT}/usr/libexec/gcc/m68k-linux-gnu/13.3.0/plugin" \
       "${SYSROOT}/usr/lib/gcc/m68k-linux-gnu/13.3.0/plugin" 2>/dev/null || true
find "${SYSROOT}" -name '*.la' -delete 2>/dev/null || true

# Deduplicate GCC/binutils hardlinked executables with relative symlinks
for pair in \
    "m68k-linux-gnu-gcc:gcc" \
    "m68k-linux-gnu-gcc-13.3.0:gcc" \
    "c++:g++" \
    "m68k-linux-gnu-c++:g++" \
    "m68k-linux-gnu-g++:g++" \
    "m68k-linux-gnu-gfortran:gfortran" \
    "m68k-linux-gnu-gcc-ar:gcc-ar" \
    "m68k-linux-gnu-gcc-nm:gcc-nm" \
    "m68k-linux-gnu-gcc-ranlib:gcc-ranlib" \
    "ld.bfd:ld"; do
    dst="${SYSROOT}/usr/bin/${pair%%:*}"
    src="${pair#*:}"
    if [ -e "${SYSROOT}/usr/bin/${src}" ]; then
        rm -f "${dst}"
        ln -sf "${src}" "${dst}"
    fi
done
mkdir -p "${SYSROOT}/usr/m68k-linux-gnu/bin"
for t in ar as ld ld.bfd nm objcopy objdump ranlib readelf strip; do
    if [ -e "${SYSROOT}/usr/bin/${t}" ]; then
        rm -f "${SYSROOT}/usr/m68k-linux-gnu/bin/${t}"
        ln -sf "../../bin/${t}" "${SYSROOT}/usr/m68k-linux-gnu/bin/${t}"
    fi
done
mkdir -p "${SYSROOT}/usr/lib/bfd-plugins"
if [ -e "${SYSROOT}/usr/libexec/gcc/m68k-linux-gnu/13.3.0/liblto_plugin.so" ]; then
    ln -sf ../../libexec/gcc/m68k-linux-gnu/13.3.0/liblto_plugin.so \
        "${SYSROOT}/usr/lib/bfd-plugins/liblto_plugin.so"
fi

# Deduplicate GCC runtime .so* between /lib and /usr/lib (single real file in /lib)
for base in libgcc_s libstdc++ libgfortran libgomp libatomic; do
    for d in "${SYSROOT}/usr/m68k-linux-gnu/lib" "${SYSROOT}/usr/lib"; do
        [ -d "${d}" ] || continue
        for f in "${d}/${base}.so"*; do
            [ -e "${f}" ] || continue
            bn="$(basename "${f}")"
            case "${bn}" in *-gdb.py) rm -f "${f}"; continue ;; esac
            if [ ! -L "${f}" ] && [ -f "${f}" ]; then
                mv -f "${f}" "${SYSROOT}/lib/${bn}"
                if [ "${d}" = "${SYSROOT}/usr/lib" ]; then
                    ln -sf "../../lib/${bn}" "${SYSROOT}/usr/lib/${bn}"
                fi
            elif [ -L "${f}" ]; then
                tgt="$(readlink "${f}")"
                tb="$(basename "${tgt}")"
                if [ -e "${SYSROOT}/lib/${tb}" ] && [ "${d}" = "${SYSROOT}/usr/lib" ]; then
                    ln -sf "${tb}" "${SYSROOT}/lib/${bn}" 2>/dev/null || true
                    ln -sf "../../lib/${tb}" "${SYSROOT}/usr/lib/${bn}"
                fi
            fi
        done
    done
    # Ensure /lib/${base}.so and .so.N soname symlinks exist after moving real files
    [ -f "${SYSROOT}/lib/libgfortran.so.5.0.0" ] && ln -sf libgfortran.so.5.0.0 "${SYSROOT}/lib/libgfortran.so.5" && ln -sf libgfortran.so.5.0.0 "${SYSROOT}/lib/libgfortran.so"
    [ -f "${SYSROOT}/lib/libgomp.so.1.0.0" ]     && ln -sf libgomp.so.1.0.0     "${SYSROOT}/lib/libgomp.so.1"     && ln -sf libgomp.so.1.0.0     "${SYSROOT}/lib/libgomp.so"
    [ -f "${SYSROOT}/lib/libatomic.so.1.2.0" ]   && ln -sf libatomic.so.1.2.0   "${SYSROOT}/lib/libatomic.so.1"   && ln -sf libatomic.so.1.2.0   "${SYSROOT}/lib/libatomic.so"
    # Ensure all /lib/${base}.so* symlinks are mirrored into /usr/lib/
    for f in "${SYSROOT}/lib/${base}.so"*; do
        [ -e "${f}" ] || continue
        bn="$(basename "${f}")"
        if [ -L "${f}" ]; then
            tb="$(basename "$(readlink "${f}")")"
            ln -sf "../../lib/${tb}" "${SYSROOT}/usr/lib/${bn}"
        else
            ln -sf "../../lib/${bn}" "${SYSROOT}/usr/lib/${bn}"
        fi
    done
done

# Retain essential gconv modules (Unicode, Western/Eastern EU, Cyrillic, DOS, Mac) and prune module configs to match
if [ -d "${BLD_DIR}/glibc-2.39/iconvdata" ]; then
    mkdir -p "${SYSROOT}/usr/lib/gconv/gconv-modules.d"
    rm -f "${SYSROOT}/usr/lib/gconv/"*.so 2>/dev/null || true
    for m in UTF-16.so UTF-32.so UNICODE.so UTF-7.so ANSI_X3.110.so \
             ISO8859-1.so ISO8859-15.so ISO8859-2.so ISO8859-5.so ISO8859-7.so ISO8859-9.so \
             CP1250.so CP1251.so CP1252.so KOI8-R.so IBM437.so IBM850.so MACINTOSH.so; do
        [ -f "${BLD_DIR}/glibc-2.39/iconvdata/${m}" ] && cp -f "${BLD_DIR}/glibc-2.39/iconvdata/${m}" "${SYSROOT}/usr/lib/gconv/"
    done
    [ -f "${BLD_DIR}/glibc-2.39/iconvdata/gconv-modules" ] && cp -f "${BLD_DIR}/glibc-2.39/iconvdata/gconv-modules" "${SYSROOT}/usr/lib/gconv/"
    [ -f "${BLD_DIR}/glibc-2.39/iconvdata/gconv-modules.d/gconv-modules-extra.conf" ] && \
        cp -f "${BLD_DIR}/glibc-2.39/iconvdata/gconv-modules.d/gconv-modules-extra.conf" "${SYSROOT}/usr/lib/gconv/gconv-modules.d/"
    python3 - "${SYSROOT}/usr/lib/gconv" <<'PY'
import os, sys
gdir = sys.argv[1]
have = {os.path.splitext(f)[0] for f in os.listdir(gdir) if f.endswith(".so")}
def filter_file(path, keep_extra=None):
    if not os.path.isfile(path): return set()
    kept_targets, kept_mods, aliases = set(), [], []
    for ln in open(path, encoding="utf-8", errors="replace").read().splitlines():
        s = ln.strip()
        if not s or s.startswith("#"): kept_mods.append(ln); continue
        parts = s.split()
        if parts[0] == "module" and len(parts) >= 4:
            if parts[3] in have:
                kept_mods.append(ln)
                if parts[1] != "INTERNAL": kept_targets.add(parts[1])
                if parts[2] != "INTERNAL": kept_targets.add(parts[2])
        elif parts[0] == "alias" and len(parts) >= 3:
            aliases.append((ln, parts[2]))
    if keep_extra: kept_targets |= keep_extra
    for ln, tgt in aliases:
        if tgt in kept_targets or tgt in ("UTF-8//", "UTF-8", "ASCII//", "UCS-4//", "UCS-4LE//", "UCS-4BE//", "WCHAR_T//"):
            kept_mods.append(ln)
    open(path, "w", encoding="utf-8").write("\n".join(kept_mods) + "\n")
    return kept_targets
t1 = filter_file(os.path.join(gdir, "gconv-modules"))
filter_file(os.path.join(gdir, "gconv-modules.d", "gconv-modules-extra.conf"), t1)
PY
fi

# Generate big-endian C.utf8, en_US.utf8, en_GB.utf8 locales for m68k glibc
if command -v localedef >/dev/null 2>&1 && \
   [ -f "${SRC_DIR}/glibc-2.39/localedata/locales/C" ] && \
   [ -f "${SRC_DIR}/glibc-2.39/localedata/charmaps/UTF-8" ]; then
    mkdir -p "${SYSROOT}/usr/lib/locale"
    for loc in C en_US en_GB; do
        if [ -f "${SRC_DIR}/glibc-2.39/localedata/locales/${loc}" ]; then
            rm -rf "${SYSROOT}/usr/lib/locale/${loc}.utf8"
            I18NPATH="${SRC_DIR}/glibc-2.39/localedata" localedef --big-endian --no-archive \
                -i "${SRC_DIR}/glibc-2.39/localedata/locales/${loc}" \
                -f "${SRC_DIR}/glibc-2.39/localedata/charmaps/UTF-8" \
                "${SYSROOT}/usr/lib/locale/${loc}.utf8"
        fi
    done
fi

find "${SYSROOT}" -type f \( -perm -0100 -o -name '*.so*' \) | while read -r f; do
    if file -b "${f}" | grep -q "ELF 32-bit MSB"; then
        m68k-linux-gnu-strip --strip-unneeded "${f}" 2>/dev/null || true
    fi
done

mkdir -p "${SYSROOT}/etc" "${SYSROOT}/tmp" "${SYSROOT}/root" "${SYSROOT}/usr/src/hello" "${SYSROOT}/var/run" "${SYSROOT}/var/log" "${SYSROOT}/var/tmp"
touch "${SYSROOT}/var/run/utmp" "${SYSROOT}/var/log/wtmp"
chmod 0664 "${SYSROOT}/var/run/utmp" "${SYSROOT}/var/log/wtmp"
ln -sfn /proc/mounts "${SYSROOT}/etc/mtab"
cat > "${SYSROOT}/etc/ld.so.conf" <<'EOF'
/lib
/usr/lib
EOF
cat > "${SYSROOT}/etc/fstab" <<'EOF'
DH0: / pfs3 rw 0 0
tmpfs /ram tmpfs rw 0 0
tmpfs /dev/shm tmpfs rw 0 0
proc /proc proc ro 0 0
EOF
cat > "${SYSROOT}/etc/shells" <<'EOF'
/bin/sh
/bin/bash
EOF
cat > "${SYSROOT}/etc/passwd" <<'EOF'
root:x:0:0:root:/root:/bin/bash
EOF
cat > "${SYSROOT}/etc/group" <<'EOF'
root:x:0:
EOF
cat > "${SYSROOT}/etc/shadow" <<'EOF'
root:*:19000:0:99999:7:::
EOF
chmod 0640 "${SYSROOT}/etc/shadow"
cat > "${SYSROOT}/etc/gshadow" <<'EOF'
root:*::
EOF
chmod 0640 "${SYSROOT}/etc/gshadow"
cat > "${SYSROOT}/etc/hosts" <<'EOF'
127.0.0.1 localhost amiga060
::1 localhost
EOF
cat > "${SYSROOT}/etc/host.conf" <<'EOF'
order hosts,bind
multi on
EOF
cat > "${SYSROOT}/etc/resolv.conf" <<'EOF'
nameserver 10.0.2.3
nameserver 1.1.1.1
EOF
cat > "${SYSROOT}/etc/networks" <<'EOF'
default		0.0.0.0
loopback	127.0.0.0
localnet	10.0.2.0
EOF
cat > "${SYSROOT}/etc/nsswitch.conf" <<'EOF'
passwd: files
group: files
shadow: files
gshadow: files
hosts: files dns
networks: files
services: files
protocols: files
rpc: files
ethers: files
EOF
cat > "${SYSROOT}/etc/services" <<'EOF'
echo		7/tcp
echo		7/udp
discard		9/tcp
discard		9/udp
daytime		13/tcp
daytime		13/udp
ftp-data	20/tcp
ftp		21/tcp
ssh		22/tcp
telnet		23/tcp
smtp		25/tcp
time		37/tcp
time		37/udp
whois		43/tcp
domain		53/tcp
domain		53/udp
bootps		67/udp
bootpc		68/udp
tftp		69/udp
gopher		70/tcp
finger		79/tcp
http		80/tcp
kerberos	88/tcp
kerberos	88/udp
pop3		110/tcp
sunrpc		111/tcp
sunrpc		111/udp
ident		113/tcp
nntp		119/tcp
ntp		123/udp
imap		143/tcp
snmp		161/udp
snmptrap	162/udp
irc		194/tcp
ldap		389/tcp
https		443/tcp
smtps		465/tcp
syslog		514/udp
printer		515/tcp
submission	587/tcp
ldaps		636/tcp
imaps		993/tcp
pop3s		995/tcp
socks		1080/tcp
nfs		2049/tcp
nfs		2049/udp
mysql		3306/tcp
postgresql	5432/tcp
redis		6379/tcp
ircs		6697/tcp
http-alt	8080/tcp
EOF
cat > "${SYSROOT}/etc/protocols" <<'EOF'
ip	0	IP
icmp	1	ICMP
igmp	2	IGMP
tcp	6	TCP
egp	8	EGP
pup	12	PUP
udp	17	UDP
ipv6	41	IPv6
gre	47	GRE
esp	50	ESP
ah	51	AH
icmpv6	58	IPv6-ICMP
sctp	132	SCTP
EOF
if [ -d /usr/share/zoneinfo ]; then
    mkdir -p "${SYSROOT}/usr/share/zoneinfo"
    for tz in \
      UTC GMT EST EST5EDT CST6CDT MST MST7MDT PST8PDT CET EET MET \
      Etc/UTC Etc/GMT Etc/GMT+0 Etc/GMT-0 \
      Europe/London Europe/Paris Europe/Berlin Europe/Madrid Europe/Rome Europe/Dublin Europe/Amsterdam Europe/Stockholm Europe/Warsaw Europe/Athens Europe/Zurich \
      America/New_York America/Chicago America/Denver America/Los_Angeles America/Toronto America/Vancouver America/Sao_Paulo America/Mexico_City \
      Asia/Tokyo Asia/Shanghai Asia/Hong_Kong Asia/Singapore Asia/Seoul Asia/Kolkata Asia/Dubai \
      Australia/Sydney Australia/Melbourne Australia/Perth \
      Pacific/Auckland Pacific/Honolulu \
      Africa/Cairo Africa/Johannesburg; do
        if [ -e "/usr/share/zoneinfo/${tz}" ]; then
            mkdir -p "${SYSROOT}/usr/share/zoneinfo/$(dirname "${tz}")"
            cp -fL "/usr/share/zoneinfo/${tz}" "${SYSROOT}/usr/share/zoneinfo/${tz}"
        fi
    done
fi
if [ -f /usr/share/zoneinfo/UTC ]; then
    cp -fL /usr/share/zoneinfo/UTC "${SYSROOT}/etc/localtime"
fi
cat > "${SYSROOT}/etc/profile" <<'EOF'
export PATH=/usr/bin:/bin:/sbin:/usr/sbin
export HOME=/root
export TMPDIR=/tmp
export TERM=vt100
export SHELL=/bin/bash
export LC_ALL=C
EOF

cat > "${SYSROOT}/usr/src/hello/hello.c" <<'EOF'
#include <stdio.h>
#include <math.h>
int main(void) {
    printf("Hello from native GCC 13.3.0 on AmigaOS68k MC68060! sqrt(144)=%.1f\n", sqrt(144.0));
    return 0;
}
EOF
cat > "${SYSROOT}/usr/src/hello/hello_cpp.cpp" <<'EOF'
#include <iostream>
#include <vector>
int main() {
    std::vector<int> v = {68, 60, 31};
    std::cout << "Hello from native G++ 13.3.0 on AmigaOS68k! vec=" << v[0] << "-" << v[1] << "-" << v[2] << std::endl;
    return 0;
}
EOF
cat > "${SYSROOT}/usr/src/hello/hello_f90.f90" <<'EOF'
program hello_f90
    implicit none
    integer :: i, s
    s = 0
    do i = 1, 10
        s = s + i
    end do
    print *, "Hello from native GFortran 13.3.0 on AmigaOS68k! sum=", s
end program hello_f90
EOF
cat > "${SYSROOT}/usr/src/hello/hello_omp.c" <<'EOF'
#include <stdio.h>
#include <omp.h>
int main(void) {
    int sum = 0;
    omp_set_num_threads(4);
    #pragma omp parallel for reduction(+:sum)
    for (int i = 1; i <= 100; i++) sum += i;
    printf("Hello from native OpenMP (libgomp) on AmigaOS68k! sum=%d\n", sum);
    return 0;
}
EOF
cat > "${SYSROOT}/usr/src/hello/Makefile" <<'EOF'
all: hello hello_cpp hello_f90 hello_omp
	./hello
	./hello_cpp
	./hello_f90
	./hello_omp
hello: hello.c
	gcc -O2 hello.c -lm -o hello
hello_cpp: hello_cpp.cpp
	g++ -O2 hello_cpp.cpp -o hello_cpp
hello_f90: hello_f90.f90
	gfortran -O2 hello_f90.f90 -o hello_f90
hello_omp: hello_omp.c
	gcc -O2 -fopenmp hello_omp.c -o hello_omp
clean:
	rm -f hello hello_cpp hello_f90 hello_omp
EOF

echo "=== Sysroot Summary ==="
du -sh "${SYSROOT}"
echo "Total entries (files+dirs+symlinks): $(find "${SYSROOT}" | wc -l)"
