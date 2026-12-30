#!/usr/bin/env bash
set -euo pipefail

# Build CPython 3.12.16 + C-extension dependencies + popular pure-Python wheels
# + AmI x64 ARexx Python bridge for MC68060 in build/m68k-sysroot.
#
# Usage:
#   bash posix_gnu/recipes/build_python3.sh [deps|python|wheels|arexx|pyc|all]
#
# Builds static non-PIC python3.12 (--disable-shared, -Wl,-export-dynamic for
# lib-dynload/*.so extensions) with PEP 552 unchecked-hash precompiled .pyc files.
#
# Dependencies cross-compiled into build/m68k-sysroot/usr:
#   - bzip2 1.0.8 (shared libbz2.so.1.0 + PIC for _bz2 extension)
#   - libffi 3.4.6 (_ctypes)
#   - expat 2.6.4 (pyexpat / xml.parsers.expat)
#   - sqlite 3.47.2 (_sqlite3 with FTS5/JSON1/RTree)
#   - readline 8.2 (REPL editing & history, linked against ncursesw)
# Reuses existing sysroot shared libraries:
#   - OpenSSL 3.0.15 (_ssl, _hashlib)
#   - zlib 1.3.1 (zlib, binascii)
#   - xz 5.6.2 (_lzma)
#   - ncursesw 6.5 (_curses, _curses_panel)

MODE="${1:-all}"
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
SYSROOT="${REPO_ROOT}/build/m68k-sysroot"
SRC_DIR="/tmp/py3_src"
BLD_DIR="/tmp/py3_bld"
PY_VER="3.12.16"
PY_MM="3.12"
BUILD_PY="${BUILD_PY:-/opt/pyenv/shims/python3}"
if [ ! -x "${BUILD_PY}" ]; then
    BUILD_PY="$(command -v python3)"
fi

JOBS="$(nproc)"
if [ "${JOBS}" -gt 4 ]; then JOBS=4; fi

if [ ! -f "${SYSROOT}/lib/libc.so.6" ]; then
    echo "ERROR: ${SYSROOT}/lib/libc.so.6 not found. Run build_gnu_sysroot.sh first." >&2
    exit 1
fi

HOST_TRIPLET="m68k-linux-gnu"
BUILD_TRIPLET="x86_64-linux-gnu"
BASE_FLAGS="-m68060 -O2 -g0 -U_TIME_BITS -U_FILE_OFFSET_BITS -U_FORTIFY_SOURCE"
SYS_LINK="-B${SYSROOT}/usr/lib -L${SYSROOT}/usr/lib -L${SYSROOT}/lib"
SYS_CFLAGS="${BASE_FLAGS} --sysroot=${SYSROOT} -isystem ${SYSROOT}/usr/include"
SYS_CPPFLAGS="--sysroot=${SYSROOT} -isystem ${SYSROOT}/usr/include"
SYS_LDFLAGS="--sysroot=${SYSROOT} ${SYS_LINK}"

mkdir -p "${SYSROOT}/usr/bin" "${SYSROOT}/usr/lib/pkgconfig" "${SYSROOT}/usr/include" \
         "${SYSROOT}/lib" "${SYSROOT}/usr/share/python-wheels" "${SRC_DIR}" "${BLD_DIR}"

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
            *) echo "Unknown tarball format: ${tarball}" >&2; exit 1 ;;
        esac
    fi
}

sanitize_pc() {
    local pc="$1"
    if [ -f "${pc}" ]; then
        sed -i "s|-L${SYSROOT}/usr/lib|-L\${libdir}|g; s|-L${SYSROOT}/lib||g; s|${SYSROOT}||g" "${pc}"
    fi
}

mirror_so() {
    local pattern="$1"
    for so in ${SYSROOT}/usr/lib/${pattern}; do
        [ -f "${so}" ] && [ ! -L "${so}" ] || continue
        m68k-linux-gnu-strip --strip-unneeded "${so}" || true
        local bn
        bn="$(basename "${so}")"
        cp -f "${so}" "${SYSROOT}/lib/${bn}"
        local base_so="${bn%%.so.*}.so"
        local soname
        soname="$(m68k-linux-gnu-readelf -d "${so}" 2>/dev/null | sed -n 's/.*Library soname: \[\(.*\)\].*/\1/p' | head -n 1)"
        if [ -n "${soname}" ] && [ "${soname}" != "${bn}" ]; then
            ln -sf "${bn}" "${SYSROOT}/lib/${soname}"
            ln -sf "${bn}" "${SYSROOT}/usr/lib/${soname}"
        fi
        if [ -n "${soname}" ]; then
            ln -sf "${soname}" "${SYSROOT}/lib/${base_so}"
            ln -sf "${soname}" "${SYSROOT}/usr/lib/${base_so}"
        fi
        ln -sf "../../lib/${bn}" "${SYSROOT}/usr/lib/${bn}"
    done
}

build_bzip2_so() {
    if [ -f "${SYSROOT}/.stamp_py_bzip2_so" ]; then
        echo "[SKIP] libbz2.so already built"
        return 0
    fi
    echo "=== [DEPS 1/5] Building shared libbz2.so.1.0 (PIC) ==="
    download_and_extract "bzip2-1.0.8" "https://sourceware.org/pub/bzip2/bzip2-1.0.8.tar.gz"
    rm -rf "${BLD_DIR}/bzip2-1.0.8"
    cp -a "${SRC_DIR}/bzip2-1.0.8" "${BLD_DIR}/bzip2-1.0.8"
    (
        cd "${BLD_DIR}/bzip2-1.0.8"
        make -f Makefile-libbz2_so -j"${JOBS}" \
            CC="m68k-linux-gnu-gcc" \
            CFLAGS="-fpic -fPIC -Wall -Winline -D_FILE_OFFSET_BITS=64 ${SYS_CFLAGS}" \
            LDFLAGS="${SYS_LDFLAGS}"
        cp -f libbz2.so.1.0.8 "${SYSROOT}/usr/lib/"
        cp -f bzlib.h "${SYSROOT}/usr/include/"
        # Also rebuild static libbz2.a with -fPIC for safety
        make clean -f Makefile
        make -j"${JOBS}" libbz2.a \
            CC="m68k-linux-gnu-gcc" \
            AR="m68k-linux-gnu-ar" \
            RANLIB="m68k-linux-gnu-ranlib" \
            CFLAGS="-fPIC -Wall -Winline -D_FILE_OFFSET_BITS=64 ${SYS_CFLAGS}"
        cp -f libbz2.a "${SYSROOT}/usr/lib/"
    )
    mirror_so "libbz2.so.1.0.8"
    ln -sf libbz2.so.1.0 "${SYSROOT}/lib/libbz2.so.1"
    ln -sf libbz2.so.1.0 "${SYSROOT}/usr/lib/libbz2.so.1"
    cat > "${SYSROOT}/usr/lib/pkgconfig/bzip2.pc" <<'EOF'
prefix=/usr
exec_prefix=${prefix}
libdir=${exec_prefix}/lib
includedir=${prefix}/include

Name: bzip2
Description: Lossless, block-sorting data compression
Version: 1.0.8
Libs: -L${libdir} -lbz2
Cflags: -I${includedir}
EOF
    rm -rf "${BLD_DIR}/bzip2-1.0.8"
    touch "${SYSROOT}/.stamp_py_bzip2_so"
}

build_libffi() {
    if [ -f "${SYSROOT}/.stamp_py_libffi" ]; then
        echo "[SKIP] libffi 3.4.6 already built"
        return 0
    fi
    echo "=== [DEPS 2/5] Building libffi 3.4.6 ==="
    download_and_extract "libffi-3.4.6" "https://github.com/libffi/libffi/releases/download/v3.4.6/libffi-3.4.6.tar.gz"
    rm -rf "${BLD_DIR}/libffi-3.4.6"
    mkdir -p "${BLD_DIR}/libffi-3.4.6"
    (
        cd "${BLD_DIR}/libffi-3.4.6"
        "${SRC_DIR}/libffi-3.4.6/configure" \
            --build="${BUILD_TRIPLET}" \
            --host="${HOST_TRIPLET}" \
            --prefix=/usr \
            --enable-shared \
            --enable-static \
            --disable-docs \
            --disable-multi-os-directory \
            CC="m68k-linux-gnu-gcc" \
            AR="m68k-linux-gnu-ar" \
            RANLIB="m68k-linux-gnu-ranlib" \
            STRIP="m68k-linux-gnu-strip" \
            CFLAGS="${SYS_CFLAGS}" \
            CPPFLAGS="${SYS_CPPFLAGS}" \
            LDFLAGS="${SYS_LDFLAGS}"
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    mirror_so "libffi.so.8.*"
    sanitize_pc "${SYSROOT}/usr/lib/pkgconfig/libffi.pc"
    rm -f "${SYSROOT}/usr/lib/libffi.la"
    rm -rf "${BLD_DIR}/libffi-3.4.6"
    touch "${SYSROOT}/.stamp_py_libffi"
}

build_expat() {
    if [ -f "${SYSROOT}/.stamp_py_expat" ]; then
        echo "[SKIP] expat 2.6.4 already built"
        return 0
    fi
    echo "=== [DEPS 3/5] Building expat 2.6.4 ==="
    download_and_extract "expat-2.6.4" "https://github.com/libexpat/libexpat/releases/download/R_2_6_4/expat-2.6.4.tar.xz"
    rm -rf "${BLD_DIR}/expat-2.6.4"
    mkdir -p "${BLD_DIR}/expat-2.6.4"
    (
        cd "${BLD_DIR}/expat-2.6.4"
        "${SRC_DIR}/expat-2.6.4/configure" \
            --build="${BUILD_TRIPLET}" \
            --host="${HOST_TRIPLET}" \
            --prefix=/usr \
            --enable-shared \
            --enable-static \
            --without-docbook \
            --without-examples \
            --without-tests \
            --without-xmlwf \
            CC="m68k-linux-gnu-gcc" \
            AR="m68k-linux-gnu-ar" \
            RANLIB="m68k-linux-gnu-ranlib" \
            STRIP="m68k-linux-gnu-strip" \
            CFLAGS="${SYS_CFLAGS}" \
            CPPFLAGS="${SYS_CPPFLAGS}" \
            LDFLAGS="${SYS_LDFLAGS}"
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    mirror_so "libexpat.so.1.*"
    sanitize_pc "${SYSROOT}/usr/lib/pkgconfig/expat.pc"
    rm -f "${SYSROOT}/usr/lib/libexpat.la"
    rm -rf "${BLD_DIR}/expat-2.6.4"
    touch "${SYSROOT}/.stamp_py_expat"
}

build_sqlite3() {
    if [ -f "${SYSROOT}/.stamp_py_sqlite3" ]; then
        echo "[SKIP] sqlite 3.47.2 already built"
        return 0
    fi
    echo "=== [DEPS 4/5] Building sqlite 3.47.2 (FTS5/JSON1/RTree) ==="
    download_and_extract "sqlite-autoconf-3470200" "https://www.sqlite.org/2024/sqlite-autoconf-3470200.tar.gz"
    rm -rf "${BLD_DIR}/sqlite-3470200"
    mkdir -p "${BLD_DIR}/sqlite-3470200"
    (
        cd "${BLD_DIR}/sqlite-3470200"
        "${SRC_DIR}/sqlite-autoconf-3470200/configure" \
            --build="${BUILD_TRIPLET}" \
            --host="${HOST_TRIPLET}" \
            --prefix=/usr \
            --enable-shared \
            --enable-static \
            --enable-threadsafe \
            --disable-readline \
            --disable-editline \
            --disable-static-shell \
            CC="m68k-linux-gnu-gcc" \
            AR="m68k-linux-gnu-ar" \
            RANLIB="m68k-linux-gnu-ranlib" \
            STRIP="m68k-linux-gnu-strip" \
            CFLAGS="${SYS_CFLAGS} -DSQLITE_ENABLE_FTS5 -DSQLITE_ENABLE_JSON1 -DSQLITE_ENABLE_RTREE -DSQLITE_ENABLE_COLUMN_METADATA -DSQLITE_SECURE_DELETE" \
            CPPFLAGS="${SYS_CPPFLAGS}" \
            LDFLAGS="${SYS_LDFLAGS}"
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )
    mirror_so "libsqlite3.so.0.*"
    sanitize_pc "${SYSROOT}/usr/lib/pkgconfig/sqlite3.pc"
    if [ -f "${SYSROOT}/usr/bin/sqlite3" ]; then
        m68k-linux-gnu-strip --strip-unneeded "${SYSROOT}/usr/bin/sqlite3" || true
    fi
    rm -f "${SYSROOT}/usr/lib/libsqlite3.la"
    rm -rf "${BLD_DIR}/sqlite-3470200"
    touch "${SYSROOT}/.stamp_py_sqlite3"
}

build_readline() {
    if [ -f "${SYSROOT}/.stamp_py_readline" ]; then
        echo "[SKIP] readline 8.2 already built"
        return 0
    fi
    echo "=== [DEPS 5/5] Building GNU readline 8.2 ==="
    download_and_extract "readline-8.2" "https://ftp.gnu.org/gnu/readline/readline-8.2.tar.gz"
    rm -rf "${BLD_DIR}/readline-8.2"
    mkdir -p "${BLD_DIR}/readline-8.2"
    (
        cd "${BLD_DIR}/readline-8.2"
        bash_cv_wcwidth_broken=no \
        "${SRC_DIR}/readline-8.2/configure" \
            --build="${BUILD_TRIPLET}" \
            --host="${HOST_TRIPLET}" \
            --prefix=/usr \
            --enable-shared \
            --enable-static \
            --with-curses \
            --disable-install-examples \
            CC="m68k-linux-gnu-gcc" \
            AR="m68k-linux-gnu-ar" \
            RANLIB="m68k-linux-gnu-ranlib" \
            STRIP="m68k-linux-gnu-strip" \
            CFLAGS="${SYS_CFLAGS}" \
            CPPFLAGS="${SYS_CPPFLAGS}" \
            LDFLAGS="${SYS_LDFLAGS}"
        make -j"${JOBS}" SHLIB_XLDFLAGS="--sysroot=${SYSROOT} ${SYS_LINK}" SHLIB_LIBS="-lncursesw"
        make install DESTDIR="${SYSROOT}"
    )
    mirror_so "libreadline.so.8.*"
    mirror_so "libhistory.so.8.*"
    sanitize_pc "${SYSROOT}/usr/lib/pkgconfig/readline.pc"
    sanitize_pc "${SYSROOT}/usr/lib/pkgconfig/history.pc"
    rm -rf "${BLD_DIR}/readline-8.2"
    touch "${SYSROOT}/.stamp_py_readline"
}

build_deps() {
    build_bzip2_so
    build_libffi
    build_expat
    build_sqlite3
    build_readline
}

build_python() {
    if [ -f "${SYSROOT}/.stamp_python312" ]; then
        echo "[SKIP] CPython ${PY_VER} already built"
        return 0
    fi
    echo "=== Building CPython ${PY_VER} for m68k-linux-gnu (-m68060) ==="
    echo "    Using build python: ${BUILD_PY} ($("${BUILD_PY}" --version))"
    download_and_extract "Python-${PY_VER}" "https://www.python.org/ftp/python/${PY_VER}/Python-${PY_VER}.tar.xz"

    local site_cfg="${BLD_DIR}/py312-config.site"
    cat > "${site_cfg}" <<'EOF'
ac_cv_file__dev_ptmx=yes
ac_cv_file__dev_ptc=no
ac_cv_buggy_getaddrinfo=no
ac_cv_have_long_long_format=yes
ac_cv_aligned_required=no
ac_cv_working_tzset=yes
ac_cv_pthread_is_default=yes
py_cv_module__tkinter=n/a
py_cv_module__dbm=n/a
py_cv_module__gdbm=n/a
py_cv_module_nis=n/a
py_cv_module_ossaudiodev=n/a
EOF

    rm -rf "${BLD_DIR}/python-${PY_VER}"
    mkdir -p "${BLD_DIR}/python-${PY_VER}"
    (
        cd "${BLD_DIR}/python-${PY_VER}"
        export CONFIG_SITE="${site_cfg}"
        export PKG_CONFIG="/usr/bin/pkg-config"
        export PKG_CONFIG_LIBDIR="${SYSROOT}/usr/lib/pkgconfig"
        export PKG_CONFIG_PATH=""
        export PKG_CONFIG_SYSROOT_DIR="${SYSROOT}"
        export _PYTHON_HOST_PLATFORM="linux-m68k"
        export CC="m68k-linux-gnu-gcc"
        export CXX="m68k-linux-gnu-g++"
        export AR="m68k-linux-gnu-ar"
        export RANLIB="m68k-linux-gnu-ranlib"
        export READELF="m68k-linux-gnu-readelf"
        export STRIP="m68k-linux-gnu-strip"
        export CFLAGS="${SYS_CFLAGS}"
        export CXXFLAGS="${SYS_CFLAGS}"
        export CPPFLAGS="${SYS_CPPFLAGS} -I${SYSROOT}/usr/include/ncursesw"
        export LDFLAGS="${SYS_LDFLAGS} --sysroot=${SYSROOT} -Wl,-rpath-link,${SYSROOT}/lib:${SYSROOT}/usr/lib"
        export LIBS=""
        export CURSES_CFLAGS="-I${SYSROOT}/usr/include/ncursesw"
        export CURSES_LIBS="-lncursesw"
        export PANEL_CFLAGS="-I${SYSROOT}/usr/include/ncursesw"
        export PANEL_LIBS="-lpanelw -lncursesw"
        export LIBFFI_CFLAGS="-I${SYSROOT}/usr/include"
        export LIBFFI_LIBS="-lffi"
        export LIBEXPAT_CFLAGS="-I${SYSROOT}/usr/include"
        export LIBEXPAT_LIBS="-lexpat"
        export LIBSQLITE3_CFLAGS="-I${SYSROOT}/usr/include"
        export LIBSQLITE3_LIBS="-lsqlite3"
        export ZLIB_CFLAGS="-I${SYSROOT}/usr/include"
        export ZLIB_LIBS="-lz"
        export BZIP2_CFLAGS="-I${SYSROOT}/usr/include"
        export BZIP2_LIBS="-lbz2"
        export LIBLZMA_CFLAGS="-I${SYSROOT}/usr/include"
        export LIBLZMA_LIBS="-llzma"
        export OPENSSL_INCLUDES="-I${SYSROOT}/usr/include"
        export OPENSSL_LDFLAGS="-L${SYSROOT}/usr/lib -L${SYSROOT}/lib"
        export OPENSSL_LIBS="-lssl -lcrypto"

        "${SRC_DIR}/Python-${PY_VER}/configure" \
            --build="${BUILD_TRIPLET}" \
            --host="${HOST_TRIPLET}" \
            --prefix=/usr \
            --with-build-python="${BUILD_PY}" \
            --with-openssl="${SYSROOT}/usr" \
            --with-openssl-rpath=no \
            --with-system-ffi \
            --with-system-expat \
            --with-computed-gotos=yes \
            --with-ensurepip=no \
            --disable-shared \
            --enable-ipv6 \
            --enable-loadable-sqlite-extensions \
            --disable-test-modules \
            --without-pydebug \
            --without-dtrace \
            --without-valgrind

        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
    )

    # Remove any leftover shared libpython from earlier --enable-shared builds
    rm -f "${SYSROOT}/lib/libpython${PY_MM}.so"* "${SYSROOT}/usr/lib/libpython${PY_MM}.so"*

    # Strip interpreter (--strip-unneeded keeps .dynsym for -export-dynamic) and extension .so modules
    for bin in "${SYSROOT}/usr/bin/python${PY_MM}"; do
        if [ -f "${bin}" ] && [ ! -L "${bin}" ]; then
            m68k-linux-gnu-strip --strip-unneeded "${bin}" || true
        fi
    done
    find "${SYSROOT}/usr/lib/python${PY_MM}/lib-dynload" -name '*.so' -exec m68k-linux-gnu-strip --strip-unneeded {} + 2>/dev/null || true

    # Trim heavy/unused stdlib packages (keep pydoc & docstrings for built-in help!)
    local py_lib="${SYSROOT}/usr/lib/python${PY_MM}"
    rm -rf "${py_lib}/test" "${py_lib}/idlelib" "${py_lib}/tkinter" \
           "${py_lib}/turtledemo" "${py_lib}/ensurepip" "${py_lib}/lib2to3/tests" \
           "${py_lib}/unittest/test" "${py_lib}/ctypes/test" "${py_lib}/distutils/tests" \
           "${py_lib}/config-${PY_MM}-m68k-linux-gnu/libpython${PY_MM}.a" \
           "${SYSROOT}/usr/lib/libpython${PY_MM}.a" 2>/dev/null || true
    rm -rf "${py_lib}/site-packages/README.txt" 2>/dev/null || true
    find "${py_lib}" -type d -name 'tests' -prune -exec rm -rf {} + 2>/dev/null || true
    find "${py_lib}" -type d -name '__pycache__' -prune -exec rm -rf {} + 2>/dev/null || true

    # Remove unneeded host sysroot references from _sysconfigdata & python3-config
    sed -i "s|${SYSROOT}||g" "${py_lib}"/_sysconfigdata_*.py 2>/dev/null || true
    if [ -f "${SYSROOT}/usr/bin/python${PY_MM}-config" ]; then
        sed -i "s|${SYSROOT}||g" "${SYSROOT}/usr/bin/python${PY_MM}-config"
    fi

    # Symlinks: python -> python3, pydoc -> pydoc3, pip -> pip3 wrapper
    ln -sf "python${PY_MM}" "${SYSROOT}/usr/bin/python3"
    ln -sf "python3" "${SYSROOT}/usr/bin/python"
    ln -sf "pydoc${PY_MM}" "${SYSROOT}/usr/bin/pydoc3"
    ln -sf "pydoc3" "${SYSROOT}/usr/bin/pydoc"
    cat > "${SYSROOT}/usr/bin/pip3" <<'EOF'
#!/usr/bin/env python3
import sys
from pip._internal.cli.main import main
if __name__ == '__main__':
    sys.exit(main())
EOF
    chmod 755 "${SYSROOT}/usr/bin/pip3"
    ln -sf "pip3" "${SYSROOT}/usr/bin/pip"

    # Point default SSL certs to AmI x64 system CA bundle via sitecustomize.py
    mkdir -p "${py_lib}/site-packages"
    cat > "${py_lib}/site-packages/sitecustomize.py" <<'EOF'
"""AmI x64 Python 3 site defaults: TLS CA bundle & offline wheelhouse."""
import os

for _ca in (
    "/etc/ssl/certs/ca-certificates.crt",
    "/etc/ssl/certs/ca-fast.crt",
    "SYS:etc/ssl/certs/ca-certificates.crt",
):
    if os.path.isfile(_ca):
        os.environ.setdefault("SSL_CERT_FILE", _ca)
        os.environ.setdefault("REQUESTS_CA_BUNDLE", _ca)
        os.environ.setdefault("PIP_CERT", _ca)
        break

os.environ.setdefault("PIP_FIND_LINKS", "/usr/share/python-wheels")
os.environ.setdefault("PIP_DISABLE_PIP_VERSION_CHECK", "1")
os.environ.setdefault("PYTHONUNBUFFERED", "0")
EOF

    # Report built extension modules so we catch any missing C extensions immediately
    echo "=== Built CPython ${PY_MM} extension modules ==="
    ls -1 "${py_lib}/lib-dynload/" | tr '\n' ' '
    echo ""
    for req in _ssl _hashlib _sqlite3 _ctypes pyexpat zlib _bz2 _lzma _curses readline _socket _json; do
        if ! ls "${py_lib}/lib-dynload/${req}"*.so >/dev/null 2>&1; then
            echo "WARNING: Missing extension module: ${req}" >&2
        fi
    done

    # Verify ELF architecture, static linkage (no libpython NEEDED), low reloc count, and exported C API
    local py_bin="${SYSROOT}/usr/bin/python${PY_MM}"
    file "${py_bin}"
    m68k-linux-gnu-readelf -d "${py_bin}" | grep -E "NEEDED|RPATH|RUNPATH" || true
    if m68k-linux-gnu-readelf -d "${py_bin}" | grep -q "libpython"; then
        echo "ERROR: ${py_bin} unexpectedly links against shared libpython!" >&2
        exit 1
    fi
    local reloc_cnt
    reloc_cnt="$(m68k-linux-gnu-readelf -r "${py_bin}" | wc -l)"
    echo "=== ${py_bin} relocation lines: ${reloc_cnt} ==="
    if [ "${reloc_cnt}" -gt 1500 ]; then
        echo "ERROR: ${py_bin} has too many relocations (${reloc_cnt} > 1500)!" >&2
        exit 1
    fi
    if ! m68k-linux-gnu-readelf -W --dyn-syms "${py_bin}" | grep -q "PyModule_Create2"; then
        echo "ERROR: ${py_bin} does not export PyModule_Create2 in .dynsym (missing -export-dynamic)!" >&2
        exit 1
    fi

    # Precompile PEP 552 unchecked-hash .pyc bytecode across stdlib & site-packages
    precompile_pyc

    rm -rf "${BLD_DIR}/python-${PY_VER}"
    touch "${SYSROOT}/.stamp_python312"
    echo "[DONE] Static CPython ${PY_VER} installed into ${SYSROOT}/usr"
}

install_wheels() {
    echo "=== Installing popular pure-Python wheels + offline wheelhouse ==="
    local wheel_dir="${SYSROOT}/usr/share/python-wheels"
    local site_dir="${SYSROOT}/usr/lib/python${PY_MM}/site-packages"
    mkdir -p "${wheel_dir}" "${site_dir}"

    # Pure-Python packages (py3-none-any.whl) verified for zero native ABI risk on m68k.
    # Includes pip/packaging, HTTP/REST/GitHub APIs, CLI/TUI/syntax, web, templating,
    # config/data formats, parsing, testing, math/graph utilities.
    local pkgs=(
        pip
        setuptools
        wheel
        packaging
        certifi
        charset-normalizer
        idna
        urllib3
        requests
        httpx
        httpcore
        h11
        anyio
        sniffio
        click
        colorama
        tabulate
        tqdm
        rich
        pygments
        markdown-it-py
        mdurl
        markdown
        toml
        tomli
        jinja2
        markupsafe
        flask
        werkzeug
        itsdangerous
        blinker
        beautifulsoup4
        soupsieve
        pytest
        pluggy
        iniconfig
        six
        python-dateutil
        attrs
        pyparsing
        more-itertools
        sqlparse
        defusedxml
        pyyaml
        sympy
        mpmath
        networkx
    )

    # Download pure-Python wheels only (skip C extensions cleanly via --platform=any)
    # Note: for markupsafe & pyyaml we build/extract pure-Python fallback if only binary wheels exist.
    local dl_pkgs=()
    for p in "${pkgs[@]}"; do
        case "${p}" in
            markupsafe|pyyaml|charset-normalizer) continue ;;
            *) dl_pkgs+=("${p}") ;;
        esac
    done

    "${BUILD_PY}" -m pip download \
        --quiet \
        --only-binary=:all: \
        --platform=any \
        --python-version=312 \
        --implementation=py \
        --abi=none \
        --no-deps \
        --dest "${wheel_dir}" \
        "${dl_pkgs[@]}"

    # Also grab pure-Python wheels for typing_extensions if not already pulled
    "${BUILD_PY}" -m pip download \
        --quiet \
        --only-binary=:all: \
        --platform=any \
        --python-version=312 \
        --implementation=py \
        --abi=none \
        --no-deps \
        --dest "${wheel_dir}" \
        typing-extensions 2>/dev/null || true

    # For markupsafe, pyyaml, charset-normalizer: build pure py3-none-any wheels directly from sdist (zero C extensions)
    "${BUILD_PY}" - <<PYEOF
import os, subprocess, glob, shutil, zipfile, tarfile, tempfile

wheel_dir = "${wheel_dir}"
site_dir = "${site_dir}"
build_py = "${BUILD_PY}"

pure_specs = [
    ("MarkupSafe", "markupsafe", "src/markupsafe"),
    ("PyYAML", "pyyaml", "lib/yaml"),
    ("charset_normalizer", "charset-normalizer", "src/charset_normalizer"),
]

with tempfile.TemporaryDirectory(prefix="py_pure_") as td:
    for dist_name, pip_name, sub_dir in pure_specs:
        existing = [w for w in glob.glob(os.path.join(wheel_dir, "*.whl"))
                    if os.path.basename(w).lower().startswith(dist_name.lower() + "-")]
        if existing:
            print(f"[WHEEL] cached {os.path.basename(existing[0])}")
            continue
        print(f"[WHEEL] fetching sdist for {pip_name} via PyPI JSON API")
        import json, urllib.request
        pkg_td = os.path.join(td, pip_name)
        os.makedirs(pkg_td, exist_ok=True)
        with urllib.request.urlopen(f"https://pypi.org/pypi/{pip_name}/json", timeout=20) as resp:
            meta = json.loads(resp.read().decode("utf-8"))
        sdist_url = next(u["url"] for u in meta["urls"] if u["packagetype"] == "sdist")
        arc_path = os.path.join(pkg_td, os.path.basename(sdist_url))
        urllib.request.urlretrieve(sdist_url, arc_path)
        arcs = glob.glob(os.path.join(pkg_td, "*.tar.gz")) + glob.glob(os.path.join(pkg_td, "*.zip"))
        arc = arcs[0]
        ext_dir = os.path.join(pkg_td, "src")
        os.makedirs(ext_dir, exist_ok=True)
        if arc.endswith(".zip"):
            with zipfile.ZipFile(arc) as zf:
                zf.extractall(ext_dir)
        else:
            with tarfile.open(arc) as tf:
                tf.extractall(ext_dir)
        entries = [e for e in os.listdir(ext_dir) if os.path.isdir(os.path.join(ext_dir, e))]
        pkg_root = os.path.join(ext_dir, entries[0])
        root_name = entries[0]
        ver = root_name.rsplit("-", 1)[-1]
        src_pkg = os.path.join(pkg_root, sub_dir)
        if not os.path.isdir(src_pkg):
            alt = os.path.join(pkg_root, os.path.basename(sub_dir))
            if os.path.isdir(alt):
                src_pkg = alt
        pkg_base = os.path.basename(src_pkg)
        whl_name = f"{dist_name}-{ver}-py3-none-any.whl"
        whl_path = os.path.join(wheel_dir, whl_name)
        di = f"{dist_name}-{ver}.dist-info"
        with zipfile.ZipFile(whl_path, "w", zipfile.ZIP_DEFLATED) as zout:
            for r, dirs, files in os.walk(src_pkg):
                dirs[:] = [d for d in dirs if d not in ("__pycache__", "tests")]
                for fn in files:
                    if not fn.endswith((".py", ".pyi", "py.typed")):
                        continue
                    fp = os.path.join(r, fn)
                    rel = os.path.relpath(fp, src_pkg)
                    zout.write(fp, f"{pkg_base}/{rel}")
            zout.writestr(f"{di}/METADATA", f"Metadata-Version: 2.1\nName: {pip_name}\nVersion: {ver}\n".encode("utf-8"))
            zout.writestr(f"{di}/WHEEL", b"Wheel-Version: 1.0\nGenerator: amix64-pure\nRoot-Is-Purelib: true\nTag: py3-none-any\n")
            zout.writestr(f"{di}/RECORD", b"")
        print(f"[WHEEL] built pure wheel: {whl_name}")

# Clean any stale host-tagged wheels just in case
for whl in sorted(glob.glob(os.path.join(wheel_dir, "*.whl"))):
    bn = os.path.basename(whl)
    if not bn.endswith("-none-any.whl"):
        print(f"[WHEEL] WARNING: removing non-pure wheel {bn}")
        os.unlink(whl)

# Unpack every pure-Python wheel cleanly into site-packages (skip tests/__pycache__/C files)
whls = sorted(glob.glob(os.path.join(wheel_dir, "*.whl")))
print(f"[WHEEL] Unpacking {len(whls)} pure-Python wheels into {site_dir}")
for whl in whls:
    with zipfile.ZipFile(whl, "r") as zf:
        for info in zf.infolist():
            name = info.filename
            if name.endswith(("/", ".so", ".pyd", ".c", ".h", ".pyx")) or "/tests/" in name or "/__pycache__/" in name:
                continue
            target = os.path.join(site_dir, name)
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with zf.open(info) as src, open(target, "wb") as dst:
                shutil.copyfileobj(src, dst)
print("[WHEEL] Done unpacking all wheels.")
PYEOF

    # Ensure no x86_64 ELF accidentally entered site-packages
    local bad_so
    bad_so="$(find "${site_dir}" -name '*.so' 2>/dev/null || true)"
    if [ -n "${bad_so}" ]; then
        echo "ERROR: Found stray native .so in pure site-packages: ${bad_so}" >&2
        exit 1
    fi

    # Write a concise installed wheels manifest for PyIDE Help & Pip tab
    ls -1 "${wheel_dir}"/*.whl | xargs -n1 basename > "${SYSROOT}/usr/share/python-wheels/MANIFEST.txt"
    echo "[DONE] Installed $(wc -l < "${SYSROOT}/usr/share/python-wheels/MANIFEST.txt") wheels into ${site_dir} and ${wheel_dir}"
    # Avoid importing _distutils_hack on every Python startup unless opted in
    if [ -f "${site_dir}/distutils-precedence.pth" ]; then
        sed -i "s/'local'/'stdlib'/" "${site_dir}/distutils-precedence.pth" || true
    fi
    precompile_pyc
}

install_arexx_bridge() {
    echo "=== Installing AmI x64 ARexx Python bridge (site-packages/arexx.py) ==="
    local site_dir="${SYSROOT}/usr/lib/python${PY_MM}/site-packages"
    mkdir -p "${site_dir}"
    cat > "${site_dir}/arexx.py" <<'EOF'
"""AmI x64 ARexx Bridge for Python 3.

Lets Python scripts automate AmI x64 Workbench and ARexx-enabled apps
(PYIDE, AIXASM, AMIGITHUB, AERION, AIWRITER, AMIGAWEB, WORKBENCH, etc.)
using the system `rx` command and host app `--rexx-cmd` IPC endpoints.
"""

from __future__ import annotations

import os
import shutil
import subprocess
from dataclasses import dataclass
from typing import Dict, List, Optional

__all__ = [
    "ARexxError",
    "ARexxResult",
    "send",
    "call",
    "run_script",
    "ports",
    "ping",
    "KNOWN_PORTS",
]

# Well-known AmI x64 ARexx host ports mapped to CLI fallback binaries.
KNOWN_PORTS: Dict[str, str] = {
    "PYIDE": "/usr/bin/aipyide",
    "PYIDE.1": "/usr/bin/aipyide",
    "AIXASM": "/usr/bin/aixasm",
    "AIXASM.1": "/usr/bin/aixasm",
    "AMIGITHUB": "/usr/bin/amigithub",
    "AMIGITHUB.1": "/usr/bin/amigithub",
    "AERION": "/usr/bin/aerion",
    "AERION.1": "/usr/bin/aerion",
    "AIXOPUS": "/usr/bin/aixopus",
    "CLIPMAN": "/usr/bin/clipman",
    "WORKBENCH": "WORKBENCH",
    "REXX": "REXX",
}


class ARexxError(RuntimeError):
    """Raised when an ARexx command or script fails with a non-zero RC."""

    def __init__(self, message: str, rc: int = 10, output: str = "") -> None:
        super().__init__(message)
        self.rc = rc
        self.output = output


@dataclass
class ARexxResult:
    """Result returned by sending an ARexx command or executing a script."""

    port: str
    command: str
    rc: int
    output: str

    @property
    def ok(self) -> bool:
        return self.rc == 0

    def __str__(self) -> str:
        return self.output


def _find_rx() -> Optional[str]:
    for cand in ("rx", "/C/RX", "/C/rx", "/usr/bin/rx", "SYS:Rexxc/RX"):
        p = shutil.which(cand) if os.sep not in cand else (cand if os.path.isfile(cand) else None)
        if p:
            return p
    return None


def _run(cmd: List[str], timeout: float = 15.0) -> subprocess.CompletedProcess:
    return subprocess.run(
        cmd,
        capture_output=True,
        text=True,
        timeout=timeout,
    )


def send(port: str, command: str, timeout: float = 15.0, check: bool = False) -> ARexxResult:
    """Send an ARexx command string to `port` (e.g. 'PYIDE', 'AIXASM', 'WORKBENCH')."""
    port_u = port.strip().upper()
    cli_bin = KNOWN_PORTS.get(port_u)

    # Prefer direct `--rexx-cmd` IPC when available for AmI x64 native apps
    if cli_bin and cli_bin.startswith("/") and os.path.isfile(cli_bin):
        try:
            cp = _run([cli_bin, "--rexx-cmd", command], timeout=timeout)
            out = (cp.stdout or cp.stderr or "").strip()
            res = ARexxResult(port=port_u, command=command, rc=cp.returncode, output=out)
            if check and res.rc != 0:
                raise ARexxError(f"ARexx {port_u}: {command!r} failed (RC={res.rc})", res.rc, out)
            return res
        except OSError:
            pass

    rx = _find_rx()
    if rx:
        escaped = command.replace("'", "''")
        expr = f"ADDRESS '{port_u}'; OPTIONS RESULTS; '{escaped}'; SAY RESULT"
        cp = _run([rx, expr], timeout=timeout)
        out = (cp.stdout or cp.stderr or "").strip()
        res = ARexxResult(port=port_u, command=command, rc=cp.returncode, output=out)
        if check and res.rc != 0:
            raise ARexxError(f"ARexx {port_u}: {command!r} failed (RC={res.rc})", res.rc, out)
        return res

    res = ARexxResult(
        port=port_u,
        command=command,
        rc=20,
        output=f"ARexx port '{port_u}' unreachable (no rx command found)",
    )
    if check:
        raise ARexxError(res.output, res.rc, res.output)
    return res


def call(port: str, command: str, timeout: float = 15.0) -> str:
    """Send an ARexx command, raise ARexxError on failure, and return RESULT text."""
    return send(port, command, timeout=timeout, check=True).output


def run_script(path: str, *args: str, timeout: float = 30.0) -> ARexxResult:
    """Execute a `.rexx` script via the AmI x64 `rx` interpreter."""
    rx = _find_rx()
    if not rx:
        return ARexxResult(port="REXX", command=path, rc=20, output="rx interpreter not found")
    cp = _run([rx, path, *args], timeout=timeout)
    out = (cp.stdout or cp.stderr or "").strip()
    return ARexxResult(port="REXX", command=path, rc=cp.returncode, output=out)


def ports() -> List[str]:
    """Return available AmI x64 ARexx ports."""
    found: List[str] = []
    for name, target in KNOWN_PORTS.items():
        if name.endswith(".1"):
            continue
        if target.startswith("/") and os.path.isfile(target):
            found.append(name)
        elif target in ("WORKBENCH", "REXX"):
            found.append(name)
    return sorted(set(found))


def ping(port: str) -> bool:
    """Return True if `port` responds cleanly to a STATUS/PING probe."""
    res = send(port, "STATUS", timeout=5.0)
    return res.rc == 0
EOF
    echo "[DONE] Installed ${site_dir}/arexx.py"
    precompile_pyc
}

precompile_pyc() {
    local py_lib="${SYSROOT}/usr/lib/python${PY_MM}"
    if [ ! -d "${py_lib}" ]; then
        echo "[SKIP] ${py_lib} not present yet; skipping .pyc precompilation"
        return 0
    fi
    echo "=== Precompiling PEP 552 unchecked-hash .pyc bytecode in ${py_lib} ==="
    "${BUILD_PY}" -m compileall -q -f -j "${JOBS}" \
        --invalidation-mode=unchecked-hash \
        -d "/usr/lib/python${PY_MM}" \
        "${py_lib}" || true
    local pyc_cnt
    pyc_cnt="$(find "${py_lib}" -name '*.pyc' | wc -l)"
    echo "[DONE] Generated ${pyc_cnt} .pyc bytecode files"
}

case "${MODE}" in
    deps)   build_deps ;;
    python) build_python ;;
    wheels) install_wheels ;;
    arexx)  install_arexx_bridge ;;
    pyc)    precompile_pyc ;;
    all)
        build_deps
        build_python
        install_wheels
        install_arexx_bridge
        precompile_pyc
        ;;
    *)
        echo "Usage: $0 [deps|python|wheels|arexx|pyc|all]" >&2
        exit 1
        ;;
esac
