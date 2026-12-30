#!/usr/bin/env bash
# Cross-compile & install full-specification MC68060 system libraries:
#   1. zlib 1.3.1 (shared + static)
#   2. liblzma / XZ Utils 5.6.2 (shared + static + CLI)
#   3. zstd 1.5.6 (shared + static + CLI)
#   4. OpenSSL 3.0.15 (shared + static + legacy provider + CLI)
#   5. LibreSSL 3.9.2 (coexisting in /usr/libressl + libtls global)
#   6. GnuTLS 3.8.7 + GMP 6.3.0 (shared) + Nettle 3.10 + libtasn1 4.19.0
#   7. libxml2 2.13.5 (shared + static + xmllint/xmlcatalog)
#   8. LLVM libc++ + libc++abi 18.1.8 (shared + static + g++-libcxx wrapper)
#
# Usage:
#   bash scripts/build_syslibs_m68k.sh
#   ONLY="zlib zstd" FORCE=1 bash scripts/build_syslibs_m68k.sh
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SYSROOT="${REPO_ROOT}/build/m68k-sysroot"
SRC_DIR="/tmp/gnu_src"
BLD_DIR="/tmp/gnu_build/syslibs"
CC_M68K="m68k-linux-gnu-gcc"
CXX_M68K="m68k-linux-gnu-g++"
AR_M68K="m68k-linux-gnu-ar"
RANLIB_M68K="m68k-linux-gnu-ranlib"
STRIP_M68K="m68k-linux-gnu-strip"
READELF_M68K="m68k-linux-gnu-readelf"
HOST_TRIPLET="$(gcc -dumpmachine)"
NPROC="$(nproc)"

COMMON_CFLAGS="-m68060 -O2 -fPIC --sysroot=${SYSROOT}"
COMMON_LDFLAGS="--sysroot=${SYSROOT} -L${SYSROOT}/usr/lib -L${SYSROOT}/lib -Wl,-rpath-link,${SYSROOT}/lib -Wl,-rpath-link,${SYSROOT}/usr/lib"

export PKG_CONFIG_LIBDIR="${SYSROOT}/usr/lib/pkgconfig"
export PKG_CONFIG_SYSROOT_DIR="${SYSROOT}"
export PKG_CONFIG_PATH=""

ONLY_LIST="${ONLY:-all}"
FORCE="${FORCE:-0}"

should_build() {
    local name="$1"
    if [[ "${ONLY_LIST}" == "all" ]]; then
        return 0
    fi
    for item in ${ONLY_LIST}; do
        if [[ "${item}" == "${name}" ]]; then
            return 0
        fi
    done
    return 1
}

mkdir -p "${SRC_DIR}" "${BLD_DIR}" "${SYSROOT}/lib" "${SYSROOT}/usr/lib" \
         "${SYSROOT}/usr/lib/pkgconfig" "${SYSROOT}/usr/include" \
         "${SYSROOT}/usr/bin" "${SYSROOT}/bin"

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

# install_so <src_so_file> <soname> <linkname>
install_so() {
    local src="$1"
    local soname="$2"
    local linkname="${3:-}"
    local real_src
    real_src="$(readlink -f "${src}")"
    local base
    base="$(basename "${real_src}")"

    cp -f "${real_src}" "${SYSROOT}/lib/${base}"
    chmod 755 "${SYSROOT}/lib/${base}"
    strip_bin "${SYSROOT}/lib/${base}"

    if [[ -n "${soname}" && "${soname}" != "${base}" ]]; then
        ln -sf "${base}" "${SYSROOT}/lib/${soname}"
    fi
    if [[ -n "${linkname}" && "${linkname}" != "${soname}" && "${linkname}" != "${base}" ]]; then
        ln -sf "${soname:-${base}}" "${SYSROOT}/lib/${linkname}"
    fi

    # Mirror symlinks into /usr/lib pointing to ../../lib/<base>
    ln -sf "../../lib/${base}" "${SYSROOT}/usr/lib/${base}"
    if [[ -n "${soname}" && "${soname}" != "${base}" ]]; then
        ln -sf "${base}" "${SYSROOT}/usr/lib/${soname}"
    fi
    if [[ -n "${linkname}" && "${linkname}" != "${soname}" && "${linkname}" != "${base}" ]]; then
        ln -sf "${soname:-${base}}" "${SYSROOT}/usr/lib/${linkname}"
    fi
    return 0
}

get_soname() {
    "${READELF_M68K}" -d "$1" 2>/dev/null | sed -n 's/.*SONAME.*\[\([^]]*\)\].*/\1/p' | head -n1
}

# ---------------------------------------------------------------------------
# 1. zlib 1.3.1 (shared + static)
# ---------------------------------------------------------------------------
if should_build zlib; then
    echo "=== [1/8] zlib 1.3.1 (shared + static) ==="
    if [[ "${FORCE}" != "1" && -f "${SYSROOT}/lib/libz.so.1.3.1" && -f "${SYSROOT}/usr/lib/libz.a" ]]; then
        echo "[skip] zlib 1.3.1 already installed"
    else
        Z_SRC="${SRC_DIR}/zlib-1.3.1"
        if [[ ! -d "${Z_SRC}" ]]; then
            Z_TAR="$(fetch https://zlib.net/zlib-1.3.1.tar.gz)"
            tar -xf "${Z_TAR}" -C "${SRC_DIR}"
        fi
        Z_BLD="${BLD_DIR}/zlib-1.3.1"
        rm -rf "${Z_BLD}"
        cp -a "${Z_SRC}" "${Z_BLD}"
        pushd "${Z_BLD}" >/dev/null
        CHOST=m68k-linux-gnu \
        CC="${CC_M68K}" \
        AR="${AR_M68K}" \
        RANLIB="${RANLIB_M68K}" \
        CFLAGS="${COMMON_CFLAGS}" \
        LDFLAGS="${COMMON_LDFLAGS}" \
        ./configure --prefix=/usr
        make -j"${NPROC}"
        cp -f zlib.h zconf.h "${SYSROOT}/usr/include/"
        cp -f libz.a "${SYSROOT}/usr/lib/libz.a"
        chmod 644 "${SYSROOT}/usr/lib/libz.a"
        sed -e 's|^prefix=.*|prefix=/usr|' \
            -e 's|^exec_prefix=.*|exec_prefix=${prefix}|' \
            zlib.pc > "${SYSROOT}/usr/lib/pkgconfig/zlib.pc"
        install_so libz.so.1.3.1 libz.so.1 libz.so
        popd >/dev/null
    fi
fi

# ---------------------------------------------------------------------------
# 2. liblzma / XZ Utils 5.6.2 (shared + static + CLI)
# ---------------------------------------------------------------------------
if should_build lzma; then
    echo "=== [2/8] liblzma / XZ Utils 5.6.2 (shared + static + CLI) ==="
    if [[ "${FORCE}" != "1" && -f "${SYSROOT}/lib/liblzma.so.5.6.2" && -f "${SYSROOT}/usr/lib/liblzma.a" ]]; then
        echo "[skip] liblzma 5.6.2 already installed"
    else
        XZ_SRC="${SRC_DIR}/xz-5.6.2"
        if [[ ! -d "${XZ_SRC}" ]]; then
            XZ_TAR="$(fetch https://github.com/tukaani-project/xz/releases/download/v5.6.2/xz-5.6.2.tar.xz)"
            tar -xf "${XZ_TAR}" -C "${SRC_DIR}"
        fi
        XZ_BLD="${BLD_DIR}/xz-5.6.2"
        XZ_STG="${BLD_DIR}/stage_xz"
        rm -rf "${XZ_BLD}" "${XZ_STG}" && mkdir -p "${XZ_BLD}" "${XZ_STG}"
        pushd "${XZ_BLD}" >/dev/null
        CC="${CC_M68K}" \
        CFLAGS="${COMMON_CFLAGS}" \
        LDFLAGS="${COMMON_LDFLAGS}" \
        "${XZ_SRC}/configure" \
            --host=m68k-linux-gnu \
            --build="${HOST_TRIPLET}" \
            --prefix=/usr \
            --enable-shared \
            --enable-static \
            --enable-threads=posix \
            --disable-nls \
            --disable-doc
        make -j"${NPROC}"
        make DESTDIR="${XZ_STG}" install
        cp -a "${XZ_STG}/usr/include/lzma.h" "${SYSROOT}/usr/include/"
        rm -rf "${SYSROOT}/usr/include/lzma"
        cp -a "${XZ_STG}/usr/include/lzma" "${SYSROOT}/usr/include/"
        cp -f "${XZ_STG}/usr/lib/liblzma.a" "${SYSROOT}/usr/lib/liblzma.a"
        cp -f "${XZ_STG}/usr/lib/pkgconfig/liblzma.pc" "${SYSROOT}/usr/lib/pkgconfig/liblzma.pc"
        # Ensure Cflags: does not force -DLZMA_API_STATIC
        sed -i 's/^Cflags:\(.*\)-DLZMA_API_STATIC/Cflags:\1/' "${SYSROOT}/usr/lib/pkgconfig/liblzma.pc"
        install_so "${XZ_STG}/usr/lib/liblzma.so.5.6.2" liblzma.so.5 liblzma.so
        for b in xz xzdec lzmadec; do
            if [[ -f "${XZ_STG}/usr/bin/${b}" ]]; then
                cp -f "${XZ_STG}/usr/bin/${b}" "${SYSROOT}/usr/bin/${b}"
                strip_bin "${SYSROOT}/usr/bin/${b}"
            fi
        done
        for lnk in unxz xzcat lzma unlzma lzcat; do
            ln -sf xz "${SYSROOT}/usr/bin/${lnk}"
        done
        ln -sf ../usr/bin/xz "${SYSROOT}/bin/xz"
        ln -sf ../usr/bin/unxz "${SYSROOT}/bin/unxz"
        ln -sf ../usr/bin/xzcat "${SYSROOT}/bin/xzcat"
        popd >/dev/null
    fi
fi

# ---------------------------------------------------------------------------
# 3. zstd 1.5.6 (shared + static + CLI)
# ---------------------------------------------------------------------------
if should_build zstd; then
    echo "=== [3/8] zstd 1.5.6 (shared + static + CLI) ==="
    if [[ "${FORCE}" != "1" && -f "${SYSROOT}/lib/libzstd.so.1.5.6" && -f "${SYSROOT}/usr/bin/zstd" ]]; then
        echo "[skip] zstd 1.5.6 already installed"
    else
        ZSTD_SRC="${SRC_DIR}/zstd-1.5.6"
        if [[ ! -d "${ZSTD_SRC}" ]]; then
            ZSTD_TAR="$(fetch https://github.com/facebook/zstd/releases/download/v1.5.6/zstd-1.5.6.tar.gz)"
            tar -xf "${ZSTD_TAR}" -C "${SRC_DIR}"
        fi
        ZSTD_BLD="${BLD_DIR}/zstd-1.5.6"
        rm -rf "${ZSTD_BLD}"
        cp -a "${ZSTD_SRC}" "${ZSTD_BLD}"
        pushd "${ZSTD_BLD}" >/dev/null
        CC="${CC_M68K}" \
        AR="${AR_M68K}" \
        CFLAGS="${COMMON_CFLAGS} -DZSTD_DISABLE_ASM" \
        LDFLAGS="${COMMON_LDFLAGS}" \
        make -j"${NPROC}" \
            PREFIX=/usr \
            HAVE_THREAD=1 \
            HAVE_ZLIB=1 \
            HAVE_LZMA=1 \
            HAVE_LZ4=0 \
            ZSTD_LIB_COMPRESSION=1 \
            ZSTD_LIB_DECOMPRESSION=1 \
            ZSTD_LIB_DICTBUILDER=1 \
            ZSTD_LIB_DEPRECATED=1 \
            lib-mt
        CC="${CC_M68K}" \
        AR="${AR_M68K}" \
        CFLAGS="${COMMON_CFLAGS} -DZSTD_DISABLE_ASM" \
        LDFLAGS="${COMMON_LDFLAGS} -lpthread -lz -llzma" \
        make -C programs -j"${NPROC}" \
            PREFIX=/usr \
            HAVE_THREAD=1 \
            HAVE_ZLIB=1 \
            HAVE_LZMA=1 \
            HAVE_LZ4=0 \
            zstd
        cp -f lib/zstd.h lib/zstd_errors.h lib/zdict.h "${SYSROOT}/usr/include/"
        cp -f lib/libzstd.a "${SYSROOT}/usr/lib/libzstd.a"
        chmod 644 "${SYSROOT}/usr/lib/libzstd.a"
        sed -e 's|^prefix=.*|prefix=/usr|' \
            -e 's|^exec_prefix=.*|exec_prefix=${prefix}|' \
            -e 's|^libdir=.*|libdir=${exec_prefix}/lib|' \
            -e 's|^includedir=.*|includedir=${prefix}/include|' \
            lib/libzstd.pc > "${SYSROOT}/usr/lib/pkgconfig/libzstd.pc"
        install_so lib/libzstd.so.1.5.6 libzstd.so.1 libzstd.so
        cp -f programs/zstd "${SYSROOT}/usr/bin/zstd"
        strip_bin "${SYSROOT}/usr/bin/zstd"
        for lnk in unzstd zstdcat zstdmt; do
            ln -sf zstd "${SYSROOT}/usr/bin/${lnk}"
        done
        for scr in zstdgrep zstdless; do
            if [[ -f "programs/${scr}" ]]; then
                cp -f "programs/${scr}" "${SYSROOT}/usr/bin/${scr}"
                chmod 755 "${SYSROOT}/usr/bin/${scr}"
            fi
        done
        ln -sf ../usr/bin/zstd "${SYSROOT}/bin/zstd"
        ln -sf ../usr/bin/unzstd "${SYSROOT}/bin/unzstd"
        ln -sf ../usr/bin/zstdcat "${SYSROOT}/bin/zstdcat"
        popd >/dev/null
    fi
fi

# ---------------------------------------------------------------------------
# 4. OpenSSL 3.0.15 (shared + static + legacy provider + CLI)
# ---------------------------------------------------------------------------
if should_build openssl; then
    echo "=== [4/8] OpenSSL 3.0.15 (shared + static + legacy provider + CLI) ==="
    if [[ "${FORCE}" != "1" && -f "${SYSROOT}/lib/libssl.so.3" && -f "${SYSROOT}/lib/libcrypto.so.3" && -f "${SYSROOT}/usr/bin/openssl" ]]; then
        echo "[skip] OpenSSL 3.0.15 shared + CLI already installed"
    else
        OSSL_SRC="${SRC_DIR}/openssl-3.0.15"
        if [[ ! -d "${OSSL_SRC}" ]]; then
            OSSL_TAR="$(fetch https://www.openssl.org/source/openssl-3.0.15.tar.gz)"
            tar -xf "${OSSL_TAR}" -C "${SRC_DIR}"
        fi
        CA_BAK="${BLD_DIR}/ca-certificates.crt.bak"
        if [[ -f "${SYSROOT}/etc/ssl/certs/ca-certificates.crt" ]]; then
            cp -f "${SYSROOT}/etc/ssl/certs/ca-certificates.crt" "${CA_BAK}"
        fi
        OSSL_BLD="${BLD_DIR}/openssl-3.0.15"
        OSSL_STG="${BLD_DIR}/stage_openssl"
        rm -rf "${OSSL_BLD}" "${OSSL_STG}" && mkdir -p "${OSSL_BLD}" "${OSSL_STG}"
        pushd "${OSSL_BLD}" >/dev/null
        CC="${CC_M68K}" \
        AR="${AR_M68K}" \
        RANLIB="${RANLIB_M68K}" \
        CFLAGS="-m68060 -O2 -DB_ENDIAN --sysroot=${SYSROOT}" \
        LDFLAGS="${COMMON_LDFLAGS}" \
        "${OSSL_SRC}/Configure" linux-generic32 \
            --prefix=/usr \
            --openssldir=/etc/ssl \
            shared zlib threads \
            enable-cms enable-ec enable-ecdh enable-ecdsa \
            enable-chacha enable-poly1305 enable-blake2 enable-scrypt \
            no-asm no-tests \
            -DB_ENDIAN -latomic
        make -j"${NPROC}"
        make DESTDIR="${OSSL_STG}" install_sw install_ssldirs
        rm -rf "${SYSROOT}/usr/include/openssl"
        cp -a "${OSSL_STG}/usr/include/openssl" "${SYSROOT}/usr/include/"
        cp -f "${OSSL_STG}/usr/lib/libcrypto.a" "${SYSROOT}/usr/lib/libcrypto.a"
        cp -f "${OSSL_STG}/usr/lib/libssl.a" "${SYSROOT}/usr/lib/libssl.a"
        if [[ -d "${OSSL_STG}/usr/lib/ossl-modules" ]]; then
            mkdir -p "${SYSROOT}/usr/lib/ossl-modules"
            cp -a "${OSSL_STG}/usr/lib/ossl-modules/." "${SYSROOT}/usr/lib/ossl-modules/"
            for m in "${SYSROOT}/usr/lib/ossl-modules"/*.so; do
                [[ -f "${m}" ]] && strip_bin "${m}"
            done
        fi
        if [[ -d "${OSSL_STG}/usr/lib/engines-3" ]]; then
            mkdir -p "${SYSROOT}/usr/lib/engines-3"
            cp -a "${OSSL_STG}/usr/lib/engines-3/." "${SYSROOT}/usr/lib/engines-3/"
            for m in "${SYSROOT}/usr/lib/engines-3"/*.so; do
                [[ -f "${m}" ]] && strip_bin "${m}"
            done
        fi
        cp -f "${OSSL_STG}/usr/lib/pkgconfig/"{openssl,libssl,libcrypto}.pc "${SYSROOT}/usr/lib/pkgconfig/"
        install_so "${OSSL_STG}/usr/lib/libcrypto.so.3" libcrypto.so.3 libcrypto.so
        install_so "${OSSL_STG}/usr/lib/libssl.so.3" libssl.so.3 libssl.so
        cp -f "${OSSL_STG}/usr/bin/openssl" "${SYSROOT}/usr/bin/openssl"
        strip_bin "${SYSROOT}/usr/bin/openssl"
        mkdir -p "${SYSROOT}/etc/ssl"
        if [[ -f "${OSSL_STG}/etc/ssl/openssl.cnf" ]]; then
            cp -f "${OSSL_STG}/etc/ssl/openssl.cnf" "${SYSROOT}/etc/ssl/openssl.cnf"
        fi
        if [[ -f "${CA_BAK}" ]]; then
            mkdir -p "${SYSROOT}/etc/ssl/certs"
            cp -f "${CA_BAK}" "${SYSROOT}/etc/ssl/certs/ca-certificates.crt"
        fi
        popd >/dev/null
    fi
fi

# ---------------------------------------------------------------------------
# 5. LibreSSL 3.9.2 (coexisting in /usr/libressl + libtls global)
# ---------------------------------------------------------------------------
if should_build libressl; then
    echo "=== [5/8] LibreSSL 3.9.2 (coexisting in /usr/libressl + libtls) ==="
    if [[ "${FORCE}" != "1" && -f "${SYSROOT}/usr/libressl/bin/openssl" && -L "${SYSROOT}/usr/lib/libtls.so" ]]; then
        echo "[skip] LibreSSL 3.9.2 already installed"
    else
        LR_SRC="${SRC_DIR}/libressl-3.9.2"
        if [[ ! -d "${LR_SRC}" ]]; then
            LR_TAR="$(fetch https://ftp.openbsd.org/pub/OpenBSD/LibreSSL/libressl-3.9.2.tar.gz)"
            tar -xf "${LR_TAR}" -C "${SRC_DIR}"
        fi
        LR_BLD="${BLD_DIR}/libressl-3.9.2"
        LR_STG="${BLD_DIR}/stage_libressl"
        rm -rf "${LR_BLD}" "${LR_STG}" && mkdir -p "${LR_BLD}/generic_inc" "${LR_STG}"
        cat > "${LR_BLD}/generic_inc/bn_arch.h" <<'EOF'
#ifndef HEADER_BN_ARCH_H
#define HEADER_BN_ARCH_H
/* Generic pure-C bignum configuration for MC68060 */
#endif
EOF
        pushd "${LR_BLD}" >/dev/null
        # Do NOT pass -L${SYSROOT}/usr/lib or -L${SYSROOT}/lib here, otherwise
        # LibreSSL's libssl/libtls would link against OpenSSL 3's libcrypto.so.3/libssl.so.3!
        CC="${CC_M68K}" \
        CPPFLAGS="-I${LR_BLD}/generic_inc -DOPENSSL_NO_ASM" \
        CFLAGS="${COMMON_CFLAGS} -DOPENSSL_NO_ASM" \
        LDFLAGS="--sysroot=${SYSROOT}" \
        "${LR_SRC}/configure" \
            --host=m68k-linux-gnu \
            --build="${HOST_TRIPLET}" \
            --prefix=/usr/libressl \
            --with-openssldir=/etc/ssl \
            --enable-shared \
            --enable-static \
            --disable-asm \
            --disable-tests
        make -j"${NPROC}"
        make DESTDIR="${LR_STG}" install
        rm -rf "${SYSROOT}/usr/libressl"
        mkdir -p "${SYSROOT}/usr/libressl"
        cp -a "${LR_STG}/usr/libressl/include" "${SYSROOT}/usr/libressl/"
        cp -a "${LR_STG}/usr/libressl/lib" "${SYSROOT}/usr/libressl/"
        cp -a "${LR_STG}/usr/libressl/bin" "${SYSROOT}/usr/libressl/"
        for b in "${SYSROOT}/usr/libressl/bin"/*; do
            [[ -f "${b}" && ! -L "${b}" ]] && strip_bin "${b}"
        done
        for s in "${SYSROOT}/usr/libressl/lib"/*.so.*; do
            [[ -f "${s}" && ! -L "${s}" ]] && strip_bin "${s}"
        done

        # Install versioned LibreSSL .so files into /lib ONLY (never clobber OpenSSL .so!)
        for libbase in libtls libssl libcrypto; do
            real_so="$(find "${LR_STG}/usr/libressl/lib" -maxdepth 1 -type f -name "${libbase}.so.*" | head -n1)"
            if [[ -z "${real_so}" ]]; then
                echo "ERROR: could not find LibreSSL ${libbase}.so.*" >&2
                exit 1
            fi
            soname="$(get_soname "${real_so}")"
            real_name="$(basename "${real_so}")"
            cp -f "${real_so}" "${SYSROOT}/lib/${real_name}"
            chmod 755 "${SYSROOT}/lib/${real_name}"
            strip_bin "${SYSROOT}/lib/${real_name}"
            if [[ -n "${soname}" && "${soname}" != "${real_name}" ]]; then
                ln -sf "${real_name}" "${SYSROOT}/lib/${soname}"
            fi
            if [[ "${libbase}" == "libtls" ]]; then
                TLS_SONAME="${soname:-${real_name}}"
                ln -sf "${TLS_SONAME}" "${SYSROOT}/lib/libtls.so"
                ln -sf "../../lib/${real_name}" "${SYSROOT}/usr/lib/${real_name}"
                if [[ -n "${soname}" && "${soname}" != "${real_name}" ]]; then
                    ln -sf "${real_name}" "${SYSROOT}/usr/lib/${soname}"
                fi
                ln -sf "${TLS_SONAME}" "${SYSROOT}/usr/lib/libtls.so"
                ln -sf "../libressl/lib/libtls.a" "${SYSROOT}/usr/lib/libtls.a"
                ln -sf "../libressl/include/tls.h" "${SYSROOT}/usr/include/tls.h"
            fi
        done

        cat > "${SYSROOT}/usr/lib/pkgconfig/libtls.pc" <<'EOF'
prefix=/usr
exec_prefix=${prefix}
libdir=${exec_prefix}/lib
includedir=${prefix}/include

Name: LibreSSL-libtls
Description: Secure communications using the TLS socket protocol
Version: 3.9.2
Cflags: -I${includedir}
Libs: -L${libdir} -ltls
Libs.private: -L/usr/libressl/lib -lssl -lcrypto -lpthread
EOF
        cat > "${SYSROOT}/usr/lib/pkgconfig/libressl.pc" <<'EOF'
prefix=/usr/libressl
exec_prefix=${prefix}
libdir=${exec_prefix}/lib
includedir=${prefix}/include

Name: LibreSSL
Description: LibreSSL Secure Sockets Layer and cryptography libraries
Version: 3.9.2
Requires: libressl-ssl libressl-crypto
EOF
        cat > "${SYSROOT}/usr/lib/pkgconfig/libressl-ssl.pc" <<'EOF'
prefix=/usr/libressl
exec_prefix=${prefix}
libdir=${exec_prefix}/lib
includedir=${prefix}/include

Name: LibreSSL-libssl
Description: LibreSSL Secure Sockets Layer library
Version: 3.9.2
Requires.private: libressl-crypto
Cflags: -I${includedir}
Libs: -L${libdir} -Wl,-rpath,/lib -lssl
EOF
        cat > "${SYSROOT}/usr/lib/pkgconfig/libressl-crypto.pc" <<'EOF'
prefix=/usr/libressl
exec_prefix=${prefix}
libdir=${exec_prefix}/lib
includedir=${prefix}/include

Name: LibreSSL-libcrypto
Description: LibreSSL cryptography library
Version: 3.9.2
Cflags: -I${includedir}
Libs: -L${libdir} -Wl,-rpath,/lib -lcrypto
Libs.private: -lpthread
EOF
        mkdir -p "${SYSROOT}/usr/libressl/etc/ssl"
        if [[ -f "${LR_STG}/etc/ssl/openssl.cnf" ]]; then
            cp -f "${LR_STG}/etc/ssl/openssl.cnf" "${SYSROOT}/usr/libressl/etc/ssl/openssl.cnf"
        fi
        rm -f "${SYSROOT}/usr/bin/libressl-openssl"
        cat > "${SYSROOT}/usr/bin/libressl-openssl" <<'EOF'
#!/bin/sh
export OPENSSL_CONF="${OPENSSL_CONF:-/usr/libressl/etc/ssl/openssl.cnf}"
exec /usr/libressl/bin/openssl "$@"
EOF
        chmod 755 "${SYSROOT}/usr/bin/libressl-openssl"
        if [[ -f "${SYSROOT}/usr/libressl/bin/ocspcheck" ]]; then
            ln -sf "../libressl/bin/ocspcheck" "${SYSROOT}/usr/bin/ocspcheck"
        fi
        popd >/dev/null
    fi
fi

# ---------------------------------------------------------------------------
# 6. GnuTLS 3.8.7 + GMP 6.3.0 (shared) + Nettle 3.10 + libtasn1 4.19.0
# ---------------------------------------------------------------------------
if should_build gnutls; then
    echo "=== [6a/8] GMP 6.3.0 (shared + static) ==="
    if [[ "${FORCE}" != "1" && -f "${SYSROOT}/lib/libgmp.so.10.5.0" ]]; then
        echo "[skip] GMP 6.3.0 shared already installed"
    else
        GMP_SRC="${SRC_DIR}/gmp-6.3.0"
        if [[ ! -d "${GMP_SRC}" ]]; then
            GMP_TAR="$(fetch https://ftp.gnu.org/gnu/gmp/gmp-6.3.0.tar.xz)"
            tar -xf "${GMP_TAR}" -C "${SRC_DIR}"
        fi
        GMP_BLD="${BLD_DIR}/gmp-6.3.0"
        GMP_STG="${BLD_DIR}/stage_gmp"
        rm -rf "${GMP_BLD}" "${GMP_STG}" && mkdir -p "${GMP_BLD}" "${GMP_STG}"
        pushd "${GMP_BLD}" >/dev/null
        CC="${CC_M68K}" \
        CFLAGS="${COMMON_CFLAGS}" \
        LDFLAGS="${COMMON_LDFLAGS}" \
        "${GMP_SRC}/configure" \
            --host=m68k-linux-gnu \
            --build="${HOST_TRIPLET}" \
            --prefix=/usr \
            --enable-shared \
            --enable-static \
            --disable-assembly
        make -j"${NPROC}"
        make DESTDIR="${GMP_STG}" install
        cp -f "${GMP_STG}/usr/include/gmp.h" "${SYSROOT}/usr/include/gmp.h"
        cp -f "${GMP_STG}/usr/lib/libgmp.a" "${SYSROOT}/usr/lib/libgmp.a"
        if [[ -f "${GMP_STG}/usr/lib/pkgconfig/gmp.pc" ]]; then
            cp -f "${GMP_STG}/usr/lib/pkgconfig/gmp.pc" "${SYSROOT}/usr/lib/pkgconfig/gmp.pc"
        fi
        GMP_SO="$(find "${GMP_STG}/usr/lib" -maxdepth 1 -type f -name 'libgmp.so.10.*' | head -n1)"
        install_so "${GMP_SO}" libgmp.so.10 libgmp.so
        popd >/dev/null
    fi

    echo "=== [6b/8] Nettle 3.10 (shared + static) ==="
    if [[ "${FORCE}" != "1" && -L "${SYSROOT}/lib/libnettle.so.8" && -L "${SYSROOT}/lib/libhogweed.so.6" ]]; then
        echo "[skip] Nettle 3.10 already installed"
    else
        NT_SRC="${SRC_DIR}/nettle-3.10"
        if [[ ! -d "${NT_SRC}" ]]; then
            NT_TAR="$(fetch https://ftp.gnu.org/gnu/nettle/nettle-3.10.tar.gz)"
            tar -xf "${NT_TAR}" -C "${SRC_DIR}"
        fi
        NT_BLD="${BLD_DIR}/nettle-3.10"
        NT_STG="${BLD_DIR}/stage_nettle"
        rm -rf "${NT_BLD}" "${NT_STG}" && mkdir -p "${NT_BLD}" "${NT_STG}"
        pushd "${NT_BLD}" >/dev/null
        CC="${CC_M68K}" \
        CFLAGS="${COMMON_CFLAGS}" \
        LDFLAGS="${COMMON_LDFLAGS}" \
        "${NT_SRC}/configure" \
            --host=m68k-linux-gnu \
            --build="${HOST_TRIPLET}" \
            --prefix=/usr \
            --libdir=/usr/lib \
            --enable-shared \
            --enable-static \
            --enable-public-key \
            --disable-documentation \
            --disable-assembler
        make -j"${NPROC}"
        make DESTDIR="${NT_STG}" install
        rm -rf "${SYSROOT}/usr/include/nettle"
        cp -a "${NT_STG}/usr/include/nettle" "${SYSROOT}/usr/include/"
        cp -f "${NT_STG}/usr/lib/libnettle.a" "${SYSROOT}/usr/lib/libnettle.a"
        cp -f "${NT_STG}/usr/lib/libhogweed.a" "${SYSROOT}/usr/lib/libhogweed.a"
        cp -f "${NT_STG}/usr/lib/pkgconfig/"{nettle,hogweed}.pc "${SYSROOT}/usr/lib/pkgconfig/"
        NT_SO="$(find "${NT_STG}/usr/lib" -maxdepth 1 -type f -name 'libnettle.so.8.*' | head -n1)"
        HW_SO="$(find "${NT_STG}/usr/lib" -maxdepth 1 -type f -name 'libhogweed.so.6.*' | head -n1)"
        install_so "${NT_SO}" libnettle.so.8 libnettle.so
        install_so "${HW_SO}" libhogweed.so.6 libhogweed.so
        popd >/dev/null
    fi

    echo "=== [6c/8] libtasn1 4.19.0 (shared + static) ==="
    if [[ "${FORCE}" != "1" && -L "${SYSROOT}/lib/libtasn1.so.6" ]]; then
        echo "[skip] libtasn1 4.19.0 already installed"
    else
        TA_SRC="${SRC_DIR}/libtasn1-4.19.0"
        if [[ ! -d "${TA_SRC}" ]]; then
            TA_TAR="$(fetch https://ftp.gnu.org/gnu/libtasn1/libtasn1-4.19.0.tar.gz)"
            tar -xf "${TA_TAR}" -C "${SRC_DIR}"
        fi
        TA_BLD="${BLD_DIR}/libtasn1-4.19.0"
        TA_STG="${BLD_DIR}/stage_libtasn1"
        rm -rf "${TA_BLD}" "${TA_STG}" && mkdir -p "${TA_BLD}" "${TA_STG}"
        pushd "${TA_BLD}" >/dev/null
        CC="${CC_M68K}" \
        CFLAGS="${COMMON_CFLAGS}" \
        LDFLAGS="${COMMON_LDFLAGS}" \
        "${TA_SRC}/configure" \
            --host=m68k-linux-gnu \
            --build="${HOST_TRIPLET}" \
            --prefix=/usr \
            --enable-shared \
            --enable-static \
            --disable-doc
        make -j"${NPROC}"
        make DESTDIR="${TA_STG}" install
        cp -f "${TA_STG}/usr/include/libtasn1.h" "${SYSROOT}/usr/include/libtasn1.h"
        cp -f "${TA_STG}/usr/lib/libtasn1.a" "${SYSROOT}/usr/lib/libtasn1.a"
        cp -f "${TA_STG}/usr/lib/pkgconfig/libtasn1.pc" "${SYSROOT}/usr/lib/pkgconfig/libtasn1.pc"
        TA_SO="$(find "${TA_STG}/usr/lib" -maxdepth 1 -type f -name 'libtasn1.so.6.*' | head -n1)"
        install_so "${TA_SO}" libtasn1.so.6 libtasn1.so
        popd >/dev/null
    fi

    echo "=== [6d/8] GnuTLS 3.8.7 (shared + static + CLI) ==="
    if [[ "${FORCE}" != "1" && -L "${SYSROOT}/lib/libgnutls.so.30" && -f "${SYSROOT}/usr/bin/gnutls-cli" ]]; then
        echo "[skip] GnuTLS 3.8.7 already installed"
    else
        GN_SRC="${SRC_DIR}/gnutls-3.8.7"
        if [[ ! -d "${GN_SRC}" ]]; then
            GN_TAR="$(fetch https://www.gnupg.org/ftp/gcrypt/gnutls/v3.8/gnutls-3.8.7.tar.xz)"
            tar -xf "${GN_TAR}" -C "${SRC_DIR}"
        fi
        GN_BLD="${BLD_DIR}/gnutls-3.8.7"
        GN_STG="${BLD_DIR}/stage_gnutls"
        rm -rf "${GN_BLD}" "${GN_STG}" && mkdir -p "${GN_BLD}" "${GN_STG}"
        pushd "${GN_BLD}" >/dev/null
        CC="${CC_M68K}" \
        CXX="${CXX_M68K}" \
        CFLAGS="${COMMON_CFLAGS}" \
        CXXFLAGS="${COMMON_CFLAGS}" \
        LDFLAGS="${COMMON_LDFLAGS}" \
        GMP_CFLAGS="-I${SYSROOT}/usr/include" \
        GMP_LIBS="-L${SYSROOT}/usr/lib -lgmp" \
        NETTLE_CFLAGS="-I${SYSROOT}/usr/include" \
        NETTLE_LIBS="-L${SYSROOT}/usr/lib -lnettle" \
        HOGWEED_CFLAGS="-I${SYSROOT}/usr/include" \
        HOGWEED_LIBS="-L${SYSROOT}/usr/lib -lhogweed" \
        LIBTASN1_CFLAGS="-I${SYSROOT}/usr/include" \
        LIBTASN1_LIBS="-L${SYSROOT}/usr/lib -ltasn1" \
        LIBBROTLIENC_CFLAGS="-I${SYSROOT}/usr/include" \
        LIBBROTLIENC_LIBS="-L${SYSROOT}/usr/lib -lbrotlienc -lbrotlicommon -lm" \
        LIBBROTLIDEC_CFLAGS="-I${SYSROOT}/usr/include" \
        LIBBROTLIDEC_LIBS="-L${SYSROOT}/usr/lib -lbrotlidec -lbrotlicommon -lm" \
        "${GN_SRC}/configure" \
            --host=m68k-linux-gnu \
            --build="${HOST_TRIPLET}" \
            --prefix=/usr \
            --enable-shared \
            --enable-static \
            --disable-nls \
            --disable-doc \
            --disable-gtk-doc \
            --disable-guile \
            --without-p11-kit \
            --without-idn \
            --with-included-unistring \
            --enable-openssl-compatibility \
            --enable-cxx \
            --with-default-trust-store-file=/etc/ssl/certs/ca-certificates.crt \
            --disable-tests \
            --disable-valgrind-tests
        make -j"${NPROC}"
        make DESTDIR="${GN_STG}" install
        rm -rf "${SYSROOT}/usr/include/gnutls"
        cp -a "${GN_STG}/usr/include/gnutls" "${SYSROOT}/usr/include/"
        for a in libgnutls.a libgnutls-openssl.a libgnutlsxx.a; do
            [[ -f "${GN_STG}/usr/lib/${a}" ]] && cp -f "${GN_STG}/usr/lib/${a}" "${SYSROOT}/usr/lib/${a}"
        done
        cp -f "${GN_STG}/usr/lib/pkgconfig/gnutls.pc" "${SYSROOT}/usr/lib/pkgconfig/gnutls.pc"
        GN_SO="$(find "${GN_STG}/usr/lib" -maxdepth 1 -type f -name 'libgnutls.so.30.*' | head -n1)"
        GO_SO="$(find "${GN_STG}/usr/lib" -maxdepth 1 -type f -name 'libgnutls-openssl.so.27.*' | head -n1)"
        GX_SO="$(find "${GN_STG}/usr/lib" -maxdepth 1 -type f -name 'libgnutlsxx.so.30.*' | head -n1)"
        install_so "${GN_SO}" libgnutls.so.30 libgnutls.so
        [[ -n "${GO_SO}" ]] && install_so "${GO_SO}" libgnutls-openssl.so.27 libgnutls-openssl.so
        [[ -n "${GX_SO}" ]] && install_so "${GX_SO}" libgnutlsxx.so.30 libgnutlsxx.so
        for b in gnutls-cli gnutls-serv certtool psktool srptool; do
            if [[ -f "${GN_STG}/usr/bin/${b}" ]]; then
                cp -f "${GN_STG}/usr/bin/${b}" "${SYSROOT}/usr/bin/${b}"
                strip_bin "${SYSROOT}/usr/bin/${b}"
            fi
        done
        popd >/dev/null
    fi
fi

# ---------------------------------------------------------------------------
# 7. libxml2 2.13.5 (shared + static + xmllint/xmlcatalog)
# ---------------------------------------------------------------------------
if should_build libxml2; then
    echo "=== [7/8] libxml2 2.13.5 (shared + static + CLI) ==="
    if [[ "${FORCE}" != "1" && -L "${SYSROOT}/lib/libxml2.so.2" && -f "${SYSROOT}/usr/bin/xmllint" ]]; then
        echo "[skip] libxml2 2.13.5 already installed"
    else
        XML_SRC="${SRC_DIR}/libxml2-2.13.5"
        if [[ ! -d "${XML_SRC}" ]]; then
            XML_TAR="$(fetch https://download.gnome.org/sources/libxml2/2.13/libxml2-2.13.5.tar.xz)"
            tar -xf "${XML_TAR}" -C "${SRC_DIR}"
        fi
        XML_BLD="${BLD_DIR}/libxml2-2.13.5"
        XML_STG="${BLD_DIR}/stage_libxml2"
        rm -rf "${XML_BLD}" "${XML_STG}" && mkdir -p "${XML_BLD}" "${XML_STG}"
        pushd "${XML_BLD}" >/dev/null
        CC="${CC_M68K}" \
        CFLAGS="${COMMON_CFLAGS}" \
        LDFLAGS="${COMMON_LDFLAGS}" \
        "${XML_SRC}/configure" \
            --host=m68k-linux-gnu \
            --build="${HOST_TRIPLET}" \
            --prefix=/usr \
            --enable-shared \
            --enable-static \
            --with-zlib="${SYSROOT}/usr" \
            --with-lzma="${SYSROOT}/usr" \
            --with-iconv \
            --with-threads \
            --with-http \
            --with-catalog \
            --with-c14n \
            --with-html \
            --with-push \
            --with-reader \
            --with-writer \
            --with-sax1 \
            --with-schemas \
            --with-schematron \
            --with-tree \
            --with-valid \
            --with-xinclude \
            --with-xpath \
            --with-xptr \
            --with-pattern \
            --with-regexps \
            --with-legacy \
            --without-python \
            --without-debug
        make -j"${NPROC}"
        make DESTDIR="${XML_STG}" install
        rm -rf "${SYSROOT}/usr/include/libxml2"
        cp -a "${XML_STG}/usr/include/libxml2" "${SYSROOT}/usr/include/"
        cp -f "${XML_STG}/usr/lib/libxml2.a" "${SYSROOT}/usr/lib/libxml2.a"
        cp -f "${XML_STG}/usr/lib/pkgconfig/libxml-2.0.pc" "${SYSROOT}/usr/lib/pkgconfig/libxml-2.0.pc"
        if [[ -d "${XML_STG}/usr/lib/cmake/libxml2" ]]; then
            mkdir -p "${SYSROOT}/usr/lib/cmake"
            rm -rf "${SYSROOT}/usr/lib/cmake/libxml2"
            cp -a "${XML_STG}/usr/lib/cmake/libxml2" "${SYSROOT}/usr/lib/cmake/"
        fi
        if [[ -f "${XML_STG}/usr/bin/xml2-config" ]]; then
            sed "s|${SYSROOT}||g" "${XML_STG}/usr/bin/xml2-config" > "${SYSROOT}/usr/bin/xml2-config"
            chmod 755 "${SYSROOT}/usr/bin/xml2-config"
        fi
        XML_SO="$(find "${XML_STG}/usr/lib" -maxdepth 1 -type f -name 'libxml2.so.2.*' | head -n1)"
        install_so "${XML_SO}" libxml2.so.2 libxml2.so
        for b in xmllint xmlcatalog; do
            if [[ -f "${XML_STG}/usr/bin/${b}" ]]; then
                cp -f "${XML_STG}/usr/bin/${b}" "${SYSROOT}/usr/bin/${b}"
                strip_bin "${SYSROOT}/usr/bin/${b}"
            fi
        done
        popd >/dev/null
    fi
fi

# ---------------------------------------------------------------------------
# 8. LLVM libc++ + libc++abi 18.1.8
# ---------------------------------------------------------------------------
if should_build libcxx; then
    echo "=== [8/8] LLVM libc++ + libc++abi 18.1.8 ==="
    if [[ "${FORCE}" != "1" && -L "${SYSROOT}/lib/libc++.so.1" && -L "${SYSROOT}/lib/libc++abi.so.1" && -f "${SYSROOT}/usr/bin/g++-libcxx" ]]; then
        echo "[skip] libc++/libc++abi 18.1.8 already installed"
    else
        LLVM_ROOT="${SRC_DIR}/llvm-18.1.8"
        mkdir -p "${LLVM_ROOT}"
        for comp in runtimes cmake libcxx libcxxabi third-party; do
            if [[ ! -d "${LLVM_ROOT}/${comp}" ]]; then
                TAR="$(fetch "https://github.com/llvm/llvm-project/releases/download/llvmorg-18.1.8/${comp}-18.1.8.src.tar.xz")"
                mkdir -p "${LLVM_ROOT}/${comp}"
                tar -xf "${TAR}" -C "${LLVM_ROOT}/${comp}" --strip-components=1
            fi
        done
        if [[ ! -f "${LLVM_ROOT}/llvm/cmake/modules/AddLLVM.cmake" ]]; then
            TAR="$(fetch "https://github.com/llvm/llvm-project/releases/download/llvmorg-18.1.8/llvm-18.1.8.src.tar.xz")"
            rm -rf "${LLVM_ROOT}/llvm"
            mkdir -p "${LLVM_ROOT}/llvm"
            tar -xf "${TAR}" -C "${LLVM_ROOT}/llvm" --strip-components=1
        fi
        # MC68k Linux ABI has 2-byte BIGGEST_ALIGNMENT:
        # 1) Ensure fallback_malloc heap & FallbackMaxAlignType are at least 4-byte aligned (>= sizeof(heap_node)).
        python3 - "${LLVM_ROOT}/libcxxabi/src/fallback_malloc.cpp" <<'PYEOF'
import sys
p = sys.argv[1]
s = open(p).read()
s = s.replace("char heap[HEAP_SIZE] __attribute__((aligned));",
              "char heap[HEAP_SIZE] __attribute__((aligned(4)));")
s = s.replace("struct FallbackMaxAlignType {\n} __attribute__((aligned));",
              "struct FallbackMaxAlignType {\n} __attribute__((aligned(4)));")
open(p, "w").write(s)
PYEOF
        # 2) Non-ABI __parsed_specifications packs to 14 bytes on m68k 2-byte alignment (assert <= 16).
        sed -i 's/sizeof(__parsed_specifications<\([^>]*\)>) == 16/sizeof(__parsed_specifications<\1>) <= 16/g' \
            "${LLVM_ROOT}/libcxx/include/__format/parser_std_format_spec.h"
        TC_FILE="${BLD_DIR}/m68k_libcxx_tc.cmake"
        cat > "${TC_FILE}" <<EOF
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR m68k)
set(CMAKE_C_COMPILER ${CC_M68K})
set(CMAKE_CXX_COMPILER ${CXX_M68K})
set(CMAKE_AR ${AR_M68K})
set(CMAKE_RANLIB ${RANLIB_M68K})
set(CMAKE_SYSROOT ${SYSROOT})
set(CMAKE_C_FLAGS "-m68060 -O2" CACHE STRING "" FORCE)
set(CMAKE_CXX_FLAGS "-m68060 -O2" CACHE STRING "" FORCE)
set(CMAKE_EXE_LINKER_FLAGS "-latomic" CACHE STRING "" FORCE)
set(CMAKE_SHARED_LINKER_FLAGS "-latomic" CACHE STRING "" FORCE)
set(CMAKE_FIND_ROOT_PATH ${SYSROOT})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
EOF
        LCX_BLD="${BLD_DIR}/libcxx-18.1.8"
        LCX_STG="${BLD_DIR}/stage_libcxx"
        rm -rf "${LCX_BLD}" "${LCX_STG}"
        cmake -S "${LLVM_ROOT}/runtimes" -B "${LCX_BLD}" -G Ninja \
            -DCMAKE_TOOLCHAIN_FILE="${TC_FILE}" \
            -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_INSTALL_PREFIX=/usr \
            -DLLVM_ENABLE_RUNTIMES="libcxxabi;libcxx" \
            -DLIBCXXABI_USE_LLVM_UNWINDER=OFF \
            -DLIBCXXABI_ENABLE_SHARED=ON \
            -DLIBCXXABI_ENABLE_STATIC=ON \
            -DLIBCXXABI_ENABLE_THREADS=ON \
            -DLIBCXXABI_ENABLE_EXCEPTIONS=ON \
            -DLIBCXX_CXX_ABI=libcxxabi \
            -DLIBCXX_ENABLE_SHARED=ON \
            -DLIBCXX_ENABLE_STATIC=ON \
            -DLIBCXX_ENABLE_EXPERIMENTAL_LIBRARY=ON \
            -DLIBCXX_ENABLE_THREADS=ON \
            -DLIBCXX_ENABLE_FILESYSTEM=ON \
            -DLIBCXX_ENABLE_LOCALIZATION=ON \
            -DLIBCXX_ENABLE_EXCEPTIONS=ON \
            -DLIBCXX_ENABLE_RTTI=ON \
            -DLIBCXX_ENABLE_ABI_LINKER_SCRIPT=ON \
            -DLIBCXX_HAS_ATOMIC_LIB=ON \
            -DLIBCXX_INCLUDE_BENCHMARKS=OFF \
            -DLIBCXX_INCLUDE_TESTS=OFF \
            -DLIBCXXABI_INCLUDE_TESTS=OFF
        ninja -C "${LCX_BLD}" -j"${NPROC}"
        DESTDIR="${LCX_STG}" ninja -C "${LCX_BLD}" install

        rm -rf "${SYSROOT}/usr/include/c++/v1"
        cp -a "${LCX_STG}/usr/include/c++/v1" "${SYSROOT}/usr/include/c++/v1"
        # Copy ABI headers if installed under /usr/include/c++/v1 or /usr/include
        if [[ -d "${LCX_STG}/usr/include/m68k-linux-gnu/c++/v1" ]]; then
            cp -a "${LCX_STG}/usr/include/m68k-linux-gnu/c++/v1/." "${SYSROOT}/usr/include/c++/v1/"
        fi
        LIB_SRC_DIR="${LCX_STG}/usr/lib"
        if [[ -d "${LCX_STG}/usr/lib/m68k-linux-gnu" ]]; then
            LIB_SRC_DIR="${LCX_STG}/usr/lib/m68k-linux-gnu"
        fi
        for a in libc++.a libc++abi.a libc++experimental.a; do
            [[ -f "${LIB_SRC_DIR}/${a}" ]] && cp -f "${LIB_SRC_DIR}/${a}" "${SYSROOT}/usr/lib/${a}"
        done
        ABI_SO="$(find "${LIB_SRC_DIR}" -maxdepth 1 -type f -name 'libc++abi.so.1*' | head -n1)"
        CXX_SO="$(find "${LIB_SRC_DIR}" -maxdepth 1 -type f -name 'libc++.so.1*' | head -n1)"
        install_so "${ABI_SO}" libc++abi.so.1 libc++abi.so
        install_so "${CXX_SO}" libc++.so.1 ""
        # Linker script for -lc++ pulling in libc++abi
        printf 'INPUT(libc++.so.1 -lc++abi)\n' > "${SYSROOT}/usr/lib/libc++.so"
        cp -f "${SYSROOT}/usr/lib/libc++.so" "${SYSROOT}/lib/libc++.so"

        cat > "${SYSROOT}/usr/lib/pkgconfig/libc++.pc" <<'EOF'
prefix=/usr
exec_prefix=${prefix}
libdir=${exec_prefix}/lib
includedir=${prefix}/include

Name: libc++
Description: LLVM C++ Standard Library
Version: 18.1.8
Requires: libc++abi
Cflags: -nostdinc++ -isystem ${includedir}/c++/v1
Libs: -L${libdir} -lc++ -latomic
EOF
        cat > "${SYSROOT}/usr/lib/pkgconfig/libc++abi.pc" <<'EOF'
prefix=/usr
exec_prefix=${prefix}
libdir=${exec_prefix}/lib
includedir=${prefix}/include

Name: libc++abi
Description: LLVM C++ ABI Library
Version: 18.1.8
Cflags: -I${includedir}/c++/v1
Libs: -L${libdir} -lc++abi
EOF
        cat > "${SYSROOT}/usr/bin/g++-libcxx" <<'EOF'
#!/bin/sh
compile_only=0
for arg in "$@"; do
    case "$arg" in
        -c|-S|-E|-M|-MM|-fsyntax-only) compile_only=1 ;;
    esac
done
if [ "$compile_only" -eq 1 ]; then
    exec g++ -nostdinc++ -isystem /usr/include/c++/v1 "$@"
else
    exec g++ -nostdinc++ -isystem /usr/include/c++/v1 "$@" -nodefaultlibs -lc++ -lc++abi -latomic -lm -lgcc_s -lgcc -lc -lgcc_s -lgcc
fi
EOF
        chmod 755 "${SYSROOT}/usr/bin/g++-libcxx"
    fi
fi

# ---------------------------------------------------------------------------
# Verification: ELF arch + all NEEDED shared libs present in sysroot
# ---------------------------------------------------------------------------
if [[ "${ONLY_LIST}" == "all" || "${VERIFY:-0}" == "1" ]]; then
echo "=== Verification ==="
CHECK_BINS=(
    "${SYSROOT}/lib/libz.so.1.3.1"
    "${SYSROOT}/lib/liblzma.so.5.6.2"
    "${SYSROOT}/lib/libzstd.so.1.5.6"
    "${SYSROOT}/lib/libcrypto.so.3"
    "${SYSROOT}/lib/libssl.so.3"
    "${SYSROOT}/lib/libtls.so"
    "${SYSROOT}/lib/libgmp.so.10"
    "${SYSROOT}/lib/libnettle.so.8"
    "${SYSROOT}/lib/libhogweed.so.6"
    "${SYSROOT}/lib/libtasn1.so.6"
    "${SYSROOT}/lib/libgnutls.so.30"
    "${SYSROOT}/lib/libgnutls-openssl.so.27"
    "${SYSROOT}/lib/libgnutlsxx.so.30"
    "${SYSROOT}/lib/libxml2.so.2"
    "${SYSROOT}/lib/libc++abi.so.1"
    "${SYSROOT}/lib/libc++.so.1"
    "${SYSROOT}/usr/bin/xz"
    "${SYSROOT}/usr/bin/zstd"
    "${SYSROOT}/usr/bin/openssl"
    "${SYSROOT}/usr/libressl/bin/openssl"
    "${SYSROOT}/usr/bin/gnutls-cli"
    "${SYSROOT}/usr/bin/certtool"
    "${SYSROOT}/usr/bin/xmllint"
    "${SYSROOT}/usr/bin/xmlcatalog"
)
missing=0
for f in "${CHECK_BINS[@]}"; do
    if [[ ! -e "${f}" ]]; then
        echo "MISSING: ${f}" >&2
        missing=$((missing + 1))
        continue
    fi
    rf="$(readlink -f "${f}")"
    desc="$(file -b "${rf}")"
    if [[ "${desc}" != *"ELF 32-bit MSB"* || "${desc}" != *"Motorola m68k"* ]]; then
        echo "BAD ARCH: ${f} -> ${desc}" >&2
        missing=$((missing + 1))
        continue
    fi
    needed="$("${READELF_M68K}" -d "${rf}" 2>/dev/null | sed -n 's/.*NEEDED.*\[\([^]]*\)\].*/\1/p')"
    for lib in ${needed}; do
        if [[ ! -e "${SYSROOT}/lib/${lib}" && ! -e "${SYSROOT}/usr/lib/${lib}" ]]; then
            echo "MISSING NEEDED: ${f} needs ${lib}" >&2
            missing=$((missing + 1))
        fi
    done
    echo "OK: $(basename "${f}") [$(echo "${needed}" | tr '\n' ' ')]"
done

if [[ "${missing}" -ne 0 ]]; then
    echo "Verification FAILED with ${missing} error(s)" >&2
    exit 1
fi
echo "[build_syslibs_m68k] ALL DONE OK"
fi
