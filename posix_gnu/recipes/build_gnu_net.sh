#!/usr/bin/env bash
set -euo pipefail

# Build OpenSSL 3.0.15 LTS (static dev libs) + GNU Wget 1.25.0 (MC68060)
# and sanitize curl 8.11.1 libcurl.pc / curl-config inside build/m68k-sysroot.
#
# Usage:
#   bash posix_gnu/recipes/build_gnu_net.sh

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
SYSROOT="${REPO_ROOT}/build/m68k-sysroot"
SRC_DIR="/tmp/gnu_src"
BLD_DIR="/tmp/gnu_bld"
JOBS="$(nproc)"
if [ "${JOBS}" -gt 4 ]; then JOBS=4; fi

if [ ! -f "${SYSROOT}/lib/libc.so.6" ]; then
    echo "ERROR: ${SYSROOT}/lib/libc.so.6 not found. Run build_gnu_sysroot.sh first." >&2
    exit 1
fi

mkdir -p "${SYSROOT}/usr/bin" "${SYSROOT}/usr/lib/pkgconfig" "${SYSROOT}/usr/include" \
         "${SYSROOT}/etc" "${SRC_DIR}" "${BLD_DIR}"

HOST_TRIPLET="m68k-linux-gnu"
BUILD_TRIPLET="x86_64-linux-gnu"
BASE_FLAGS="-m68060 -O2 -g0 -U_TIME_BITS -U_FILE_OFFSET_BITS -U_FORTIFY_SOURCE"
SYS_LINK="-B${SYSROOT}/usr/lib -L${SYSROOT}/usr/lib -L${SYSROOT}/lib"
SYS_CC="m68k-linux-gnu-gcc ${BASE_FLAGS} --sysroot=${SYSROOT} ${SYS_LINK} -isystem ${SYSROOT}/usr/include"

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

sanitize_pc_host_paths() {
    local pc="$1"
    if [ -f "${pc}" ]; then
        sed -i "s|-L${SYSROOT}/usr/lib|-L\${libdir}|g; s|-L${SYSROOT}/lib||g; s|${SYSROOT}||g" "${pc}"
    fi
}

# 1. OpenSSL 3.0.15 LTS (static libssl.a + libcrypto.a, dev headers & pkgconfig only)
if [ ! -f "${SYSROOT}/.stamp_net_openssl" ]; then
    echo "=== [1/3] Building OpenSSL 3.0.15 LTS (MC68060 static libs) ==="
    download_and_extract "openssl-3.0.15" "https://github.com/openssl/openssl/releases/download/openssl-3.0.15/openssl-3.0.15.tar.gz"
    rm -rf "${BLD_DIR}/openssl-3.0.15"
    cp -a "${SRC_DIR}/openssl-3.0.15" "${BLD_DIR}/openssl-3.0.15"
    (
        cd "${BLD_DIR}/openssl-3.0.15"
        CROSS_COMPILE="" \
        CC="${SYS_CC}" \
        AR="m68k-linux-gnu-ar" \
        RANLIB="m68k-linux-gnu-ranlib" \
        ./Configure linux-generic32 \
            no-asm no-shared no-tests no-dso no-engine no-legacy no-comp \
            --prefix=/usr --openssldir=/etc/ssl \
            -DB_ENDIAN ${BASE_FLAGS} --sysroot="${SYSROOT}" -isystem "${SYSROOT}/usr/include" \
            ${SYS_LINK} -latomic
        make -j"${JOBS}" CROSS_COMPILE="" build_libs
        make DESTDIR="${SYSROOT}" install_dev
    )
    for pc in openssl.pc libssl.pc libcrypto.pc; do
        sanitize_pc_host_paths "${SYSROOT}/usr/lib/pkgconfig/${pc}"
    done
    rm -rf "${BLD_DIR}/openssl-3.0.15"
    touch "${SYSROOT}/.stamp_net_openssl"
fi

# 2. GNU Wget 1.25.0 (OpenSSL 3.0.15 + zlib)
if [ ! -f "${SYSROOT}/.stamp_net_wget" ]; then
    echo "=== [2/3] Building GNU Wget 1.25.0 (MC68060) ==="
    download_and_extract "wget-1.25.0" "https://ftp.gnu.org/gnu/wget/wget-1.25.0.tar.gz"
    python3 - "${SRC_DIR}/wget-1.25.0/src/openssl.c" <<'PYEOF'
import sys

path = sys.argv[1]
with open(path, "r") as f:
    src = f.read()

old = (
    "  SSL_CTX_set_default_verify_paths (ssl_ctx);\n"
    "  SSL_CTX_load_verify_locations (ssl_ctx, opt.ca_cert, opt.ca_directory);"
)
new = (
    "  if (opt.check_cert)\n"
    "    {\n"
    "      if (!opt.ca_cert && !opt.ca_directory)\n"
    "        SSL_CTX_set_default_verify_paths (ssl_ctx);\n"
    "      else\n"
    "        SSL_CTX_load_verify_locations (ssl_ctx, opt.ca_cert, opt.ca_directory);\n"
    "    }"
)
if new not in src:
    assert old in src, "expected CA load block not found in src/openssl.c"
    src = src.replace(old, new, 1)
    with open(path, "w") as f:
        f.write(src)
    print("[PATCH] wget src/openssl.c: skip CA loading when !opt.check_cert or custom CA set")
else:
    print("[PATCH] wget src/openssl.c: already patched")
PYEOF
    rm -rf "${BLD_DIR}/wget-1.25.0"
    mkdir -p "${BLD_DIR}/wget-1.25.0"
    (
        cd "${BLD_DIR}/wget-1.25.0"
        CC="${SYS_CC}" \
        CFLAGS="${BASE_FLAGS} --sysroot=${SYSROOT} -isystem ${SYSROOT}/usr/include" \
        LDFLAGS="--sysroot=${SYSROOT} ${SYS_LINK}" \
        LIBS="-lpthread -ldl -latomic" \
        PKG_CONFIG=pkg-config \
        PKG_CONFIG_LIBDIR="${SYSROOT}/usr/lib/pkgconfig" \
        PKG_CONFIG_SYSROOT_DIR="${SYSROOT}" \
        OPENSSL_CFLAGS="-I${SYSROOT}/usr/include" \
        OPENSSL_LIBS="-L${SYSROOT}/usr/lib -lssl -lcrypto -lz -lpthread -ldl -latomic" \
        ZLIB_CFLAGS="-I${SYSROOT}/usr/include" \
        ZLIB_LIBS="-L${SYSROOT}/usr/lib -lz" \
        ac_cv_func_malloc_0_nonnull=yes \
        ac_cv_func_realloc_0_nonnull=yes \
        gl_cv_func_working_mktime=yes \
        "${SRC_DIR}/wget-1.25.0/configure" \
            --build="${BUILD_TRIPLET}" --host="${HOST_TRIPLET}" \
            --prefix=/usr --sysconfdir=/etc \
            --with-ssl=openssl --with-openssl --with-zlib \
            --disable-ipv6 --disable-nls --disable-iri \
            --disable-pcre --disable-pcre2 --disable-debug \
            --without-libpsl --without-libidn --without-libuuid \
            --without-metalink --without-gpgme --without-cares
        make -j"${JOBS}" -C lib
        make -j"${JOBS}" -C src
        install -m 0755 src/wget "${SYSROOT}/usr/bin/wget"
        m68k-linux-gnu-strip --strip-unneeded "${SYSROOT}/usr/bin/wget"
    )
    cat > "${SYSROOT}/etc/wgetrc" <<'EOF'
ca_certificate = /etc/ssl/certs/ca-fast.crt
prefer-family = IPv4
timeout = 60
tries = 3
EOF
    rm -rf "${BLD_DIR}/wget-1.25.0"
    touch "${SYSROOT}/.stamp_net_wget"
fi

# 3. Sanitize curl 8.11.1 libcurl.pc & curl-config for on-target MC68060 gcc linking
echo "=== [3/3] Sanitizing libcurl.pc and curl-config ==="
python3 - "${SYSROOT}" <<'PYEOF'
import os, sys

sysroot = sys.argv[1]
extra_sys = "-lm -lpthread -ldl -latomic"

pc_path = os.path.join(sysroot, "usr", "lib", "pkgconfig", "libcurl.pc")
if os.path.isfile(pc_path):
    with open(pc_path, "r") as f:
        s = f.read()
    s = s.replace(f"-L{sysroot}/usr/lib", "-L${libdir}")
    s = s.replace(f"-L{sysroot}/lib", "")
    s = s.replace(sysroot, "")
    lines = []
    for ln in s.splitlines():
        if ln.startswith("Requires:"):
            continue
        if ln.startswith("Libs.private:") and "-latomic" not in ln:
            ln = ln.rstrip() + " " + extra_sys
        elif ln.startswith("Libs:") and "-latomic" not in ln:
            ln = ln.rstrip() + " " + extra_sys
        lines.append(ln)
    with open(pc_path, "w") as f:
        f.write("\n".join(lines) + "\n")
    print(f"[SANITIZE] Updated {pc_path}")

cc_path = os.path.join(sysroot, "usr", "bin", "curl-config")
if os.path.isfile(cc_path):
    with open(cc_path, "r") as f:
        s = f.read()
    s = s.replace(f"-L{sysroot}/usr/lib", "-L${exec_prefix}/lib")
    s = s.replace(f"-L{sysroot}/lib", "")
    s = s.replace(sysroot, "")
    for old in (
        '-lnghttp2"',
    ):
        if old in s and "-latomic" not in s:
            s = s.replace(old, f'-lnghttp2 {extra_sys}"')
    with open(cc_path, "w") as f:
        f.write(s)
    os.chmod(cc_path, 0o755)
    print(f"[SANITIZE] Updated {cc_path}")
PYEOF

echo "[DONE] OpenSSL 3.0.15 + GNU Wget 1.25.0 + sanitized libcurl metadata ready."
echo "[BUDGET] sysroot=$(du -sh "${SYSROOT}" | awk '{print $1}') entries=$(find "${SYSROOT}" | wc -l)"
