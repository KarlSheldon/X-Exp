#!/usr/bin/env bash
set -euo pipefail

# Build additional GNU toolchain packages into build/m68k-sysroot (Wave 2):
#   bzip2 1.0.8, xz 5.6.2, flex 2.6.4, bison 3.8.2,
#   perl 5.38.2 (via perl-cross 1.5.2, static & pruned for PFS3 inode cap),
#   autoconf 2.72, automake 1.16.5, libtool 2.4.7.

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
SYS_LINK_FLAGS="-B${SYSROOT}/usr/lib -L${SYSROOT}/usr/lib -L${SYSROOT}/lib"
SYS_CC="${CROSS_CC} --sysroot=${SYSROOT} ${SYS_LINK_FLAGS} -isystem ${SYSROOT}/usr/include"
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

# 1. bzip2 1.0.8
if [ ! -f "${SYSROOT}/.stamp_extra_bzip2" ]; then
    echo "=== [1/8] Building bzip2 1.0.8 (MC68060) ==="
    download_and_extract "bzip2-1.0.8" "https://sourceware.org/pub/bzip2/bzip2-1.0.8.tar.gz"
    rm -rf "${BLD_DIR}/bzip2-1.0.8"
    cp -a "${SRC_DIR}/bzip2-1.0.8" "${BLD_DIR}/bzip2-1.0.8"
    (
        cd "${BLD_DIR}/bzip2-1.0.8"
        make -j"${JOBS}" libbz2.a bzip2 \
            CC="${SYS_CC}" \
            AR="m68k-linux-gnu-ar" \
            RANLIB="m68k-linux-gnu-ranlib" \
            CFLAGS="-m68060 -O2 -g0 -D_FILE_OFFSET_BITS=64 --sysroot=${SYSROOT} -isystem ${SYSROOT}/usr/include" \
            LDFLAGS="${SYS_LDFLAGS}"
        mkdir -p "${SYSROOT}/usr/bin" "${SYSROOT}/usr/lib" "${SYSROOT}/usr/include"
        install -m 0755 bzip2 "${SYSROOT}/usr/bin/bzip2"
        ln -sf bzip2 "${SYSROOT}/usr/bin/bunzip2"
        ln -sf bzip2 "${SYSROOT}/usr/bin/bzcat"
        install -m 0644 libbz2.a "${SYSROOT}/usr/lib/libbz2.a"
        install -m 0644 bzlib.h "${SYSROOT}/usr/include/bzlib.h"
        m68k-linux-gnu-strip --strip-unneeded "${SYSROOT}/usr/bin/bzip2" || true
    )
    touch "${SYSROOT}/.stamp_extra_bzip2"
fi

# 2. xz 5.6.2
if [ ! -f "${SYSROOT}/.stamp_extra_xz" ]; then
    echo "=== [2/8] Building xz 5.6.2 (MC68060) ==="
    download_and_extract "xz-5.6.2" "https://github.com/tukaani-project/xz/releases/download/v5.6.2/xz-5.6.2.tar.xz"
    rm -rf "${BLD_DIR}/xz-5.6.2"
    mkdir -p "${BLD_DIR}/xz-5.6.2"
    (
        cd "${BLD_DIR}/xz-5.6.2"
        CC="${SYS_CC}" CFLAGS="${SYS_CFLAGS}" LDFLAGS="${SYS_LDFLAGS}" \
        "${SRC_DIR}/xz-5.6.2/configure" \
            --build="${BUILD_TRIPLET}" --host="${HOST_TRIPLET}" --prefix=/usr \
            --disable-shared --enable-static \
            --disable-nls --disable-doc --disable-scripts \
            --disable-lzmadec --disable-lzmainfo --disable-lzma-links
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
        m68k-linux-gnu-strip --strip-unneeded "${SYSROOT}/usr/bin/xz" || true
        rm -rf "${SYSROOT}/usr/share/doc/xz" "${SYSROOT}/usr/share/man"
    )
    touch "${SYSROOT}/.stamp_extra_xz"
fi

# 3. flex 2.6.4
if [ ! -f "${SYSROOT}/.stamp_extra_flex" ]; then
    echo "=== [3/8] Building flex 2.6.4 (MC68060) ==="
    download_and_extract "flex-2.6.4" "https://github.com/westes/flex/releases/download/v2.6.4/flex-2.6.4.tar.gz"
    rm -rf "${BLD_DIR}/flex-2.6.4"
    mkdir -p "${BLD_DIR}/flex-2.6.4"
    (
        cd "${BLD_DIR}/flex-2.6.4"
        CC="${SYS_CC}" CFLAGS="${SYS_CFLAGS}" LDFLAGS="${SYS_LDFLAGS}" \
        ac_cv_func_malloc_0_nonnull=yes \
        ac_cv_func_realloc_0_nonnull=yes \
        HELP2MAN=true \
        "${SRC_DIR}/flex-2.6.4/configure" \
            --build="${BUILD_TRIPLET}" --host="${HOST_TRIPLET}" --prefix=/usr \
            --disable-nls --disable-shared --enable-static
        make -C src -j"${JOBS}" flex libfl.la
        make -C src install-binPROGRAMS install-libLTLIBRARIES install-includeHEADERS DESTDIR="${SYSROOT}"
        ln -sf flex "${SYSROOT}/usr/bin/lex"
        m68k-linux-gnu-strip --strip-unneeded "${SYSROOT}/usr/bin/flex" || true
    )
    touch "${SYSROOT}/.stamp_extra_flex"
fi

# 4. bison 3.8.2
if [ ! -f "${SYSROOT}/.stamp_extra_bison" ]; then
    echo "=== [4/8] Building bison 3.8.2 (MC68060) ==="
    download_and_extract "bison-3.8.2" "https://ftp.gnu.org/gnu/bison/bison-3.8.2.tar.xz"
    rm -rf "${BLD_DIR}/bison-3.8.2"
    mkdir -p "${BLD_DIR}/bison-3.8.2"
    (
        cd "${BLD_DIR}/bison-3.8.2"
        CC="${SYS_CC}" CFLAGS="${SYS_CFLAGS}" LDFLAGS="${SYS_LDFLAGS}" \
        ac_cv_func_malloc_0_nonnull=yes \
        ac_cv_func_realloc_0_nonnull=yes \
        HELP2MAN=true \
        "${SRC_DIR}/bison-3.8.2/configure" \
            --build="${BUILD_TRIPLET}" --host="${HOST_TRIPLET}" --prefix=/usr \
            --disable-nls --disable-yacc --disable-examples
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
        cat > "${SYSROOT}/usr/bin/yacc" <<'EOF'
#!/bin/sh
exec /usr/bin/bison -y "$@"
EOF
        chmod 0755 "${SYSROOT}/usr/bin/yacc"
        m68k-linux-gnu-strip --strip-unneeded "${SYSROOT}/usr/bin/bison" || true
        rm -rf "${SYSROOT}/usr/share/doc/bison" "${SYSROOT}/usr/share/man" "${SYSROOT}/usr/share/info"
    )
    touch "${SYSROOT}/.stamp_extra_bison"
fi

# 5. perl 5.38.2 via perl-cross 1.5.2 (static, pruned)
if [ ! -f "${SYSROOT}/.stamp_extra_perl" ]; then
    echo "=== [5/8] Building perl 5.38.2 + perl-cross 1.5.2 (MC68060, static) ==="
    download_and_extract "perl-5.38.2" "https://www.cpan.org/src/5.0/perl-5.38.2.tar.xz"
    download_and_extract "perl-cross-1.5.2" "https://github.com/arsv/perl-cross/releases/download/1.5.2/perl-cross-1.5.2.tar.gz"
    rm -rf "${BLD_DIR}/perl-5.38.2"
    cp -a "${SRC_DIR}/perl-5.38.2" "${BLD_DIR}/perl-5.38.2"
    cp -a "${SRC_DIR}/perl-cross-1.5.2/." "${BLD_DIR}/perl-5.38.2/"
    (
        cd "${BLD_DIR}/perl-5.38.2"
        ./configure \
            --target="${HOST_TRIPLET}" \
            --prefix=/usr \
            --sysroot="${SYSROOT}" \
            --no-dynaloader \
            --all-static \
            --disable-mod=ext/re,cpan/Encode,cpan/Unicode-Collate,dist/Unicode-Normalize,cpan/Compress-Raw-Bzip2,cpan/Compress-Raw-Zlib,cpan/Math-BigInt-FastCalc,ext/Devel-Peek,dist/Devel-PPPort,ext/SDBM_File,dist/threads,dist/threads-shared \
            -Dccflags="-m68060 -U_TIME_BITS -U_FILE_OFFSET_BITS -U_FORTIFY_SOURCE --sysroot=${SYSROOT} -isystem ${SYSROOT}/usr/include -O2 -g0" \
            -Dldflags="--sysroot=${SYSROOT} -B${SYSROOT}/usr/lib -L${SYSROOT}/usr/lib -L${SYSROOT}/lib" \
            -Duseithreads=undef \
            -Dman1dir=none \
            -Dman3dir=none \
            -Dhtml1dir=none \
            -Dhtml3dir=none
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
        # perl-cross (--no-dynaloader --all-static) compiles XS extensions into perl
        # but omits their .pm wrappers during make install; copy them explicitly.
        ARCHLIB="${SYSROOT}/usr/lib/perl5/5.38.2/m68k-linux"
        mkdir -p "${ARCHLIB}"/{File/Spec,IO/Socket,Data,Time,List/Util,Scalar,Sub,B,Hash,Sys,Digest,MIME,IPC,PerlIO}
        cp -f dist/PathTools/Cwd.pm "${ARCHLIB}/Cwd.pm"
        sed -i 's/defined &DynaLoader::boot_DynaLoader/(defined \&DynaLoader::boot_DynaLoader || defined \&Cwd::bootstrap)/' "${ARCHLIB}/Cwd.pm"
        cp -f dist/PathTools/lib/File/Spec.pm "${ARCHLIB}/File/Spec.pm"
        cp -f dist/PathTools/lib/File/Spec/Unix.pm "${ARCHLIB}/File/Spec/Unix.pm"
        cp -f dist/PathTools/lib/File/Spec/Functions.pm "${ARCHLIB}/File/Spec/Functions.pm"
        cp -f ext/Fcntl/Fcntl.pm "${ARCHLIB}/Fcntl.pm"
        cp -f ext/POSIX/lib/POSIX.pm "${ARCHLIB}/POSIX.pm"
        cp -f dist/IO/IO.pm "${ARCHLIB}/IO.pm"
        cp -f dist/IO/lib/IO/*.pm "${ARCHLIB}/IO/"
        cp -f dist/IO/lib/IO/Socket/*.pm "${ARCHLIB}/IO/Socket/"
        cp -f dist/Data-Dumper/Dumper.pm "${ARCHLIB}/Data/Dumper.pm"
        cp -f dist/Time-HiRes/HiRes.pm "${ARCHLIB}/Time/HiRes.pm"
        cp -f cpan/Scalar-List-Utils/lib/List/Util.pm "${ARCHLIB}/List/Util.pm"
        cp -f cpan/Scalar-List-Utils/lib/List/Util/XS.pm "${ARCHLIB}/List/Util/XS.pm"
        cp -f cpan/Scalar-List-Utils/lib/Scalar/Util.pm "${ARCHLIB}/Scalar/Util.pm"
        cp -f cpan/Scalar-List-Utils/lib/Sub/Util.pm "${ARCHLIB}/Sub/Util.pm"
        cp -f cpan/Socket/Socket.pm "${ARCHLIB}/Socket.pm"
        cp -f ext/File-Glob/Glob.pm "${ARCHLIB}/File/Glob.pm"
        cp -f ext/File-DosGlob/lib/File/DosGlob.pm "${ARCHLIB}/File/DosGlob.pm"
        cp -f ext/attributes/attributes.pm "${ARCHLIB}/attributes.pm"
        cp -f ext/mro/mro.pm "${ARCHLIB}/mro.pm"
        cp -f ext/Opcode/Opcode.pm ext/Opcode/ops.pm "${ARCHLIB}/"
        cp -f ext/B/B.pm ext/B/O.pm "${ARCHLIB}/"
        cp -f ext/B/B/*.pm "${ARCHLIB}/B/"
        cp -f ext/Hash-Util/lib/Hash/Util.pm "${ARCHLIB}/Hash/Util.pm"
        cp -f ext/Sys-Hostname/Hostname.pm "${ARCHLIB}/Sys/Hostname.pm"
        cp -f dist/Storable/Storable.pm "${ARCHLIB}/Storable.pm"
        cp -f cpan/Digest-MD5/MD5.pm "${ARCHLIB}/Digest/MD5.pm"
        cp -f cpan/Digest-SHA/lib/Digest/SHA.pm "${ARCHLIB}/Digest/SHA.pm"
        cp -f cpan/MIME-Base64/lib/MIME/*.pm "${ARCHLIB}/MIME/"
        cp -f cpan/IPC-SysV/lib/IPC/*.pm "${ARCHLIB}/IPC/"
        cp -f cpan/Time-Piece/Piece.pm cpan/Time-Piece/Seconds.pm "${ARCHLIB}/Time/"
        cp -f ext/PerlIO-encoding/encoding.pm ext/PerlIO-mmap/mmap.pm ext/PerlIO-scalar/scalar.pm ext/PerlIO-via/via.pm "${ARCHLIB}/PerlIO/"
    )
    # Prune perl5 library heavily to stay well under PFS3 16,384 inode cap
    PERL_LIB="${SYSROOT}/usr/lib/perl5"
    if [ -d "${PERL_LIB}" ]; then
        find "${PERL_LIB}" -type f \( -name '*.pod' -o -name '*.bs' -o -name '*.3*' \) -delete
        find "${PERL_LIB}" -type d -name 'pod' -exec rm -rf {} + 2>/dev/null || true
        for pdir in \
            Unicode/Collate Unicode/Normalize Encode/CN Encode/JP Encode/KR Encode/TW Encode/EBCDIC \
            CPAN TAP Test Module/CoreList Pod Archive App Net Devel IO/Compress Compress \
            Memoize DBM_Filter Locale ExtUtils Math/BigInt Math/BigFloat \
            unicore/Test unicore/To; do
            find "${PERL_LIB}" -path "*/${pdir}" -exec rm -rf {} + 2>/dev/null || true
            find "${PERL_LIB}" -path "*/${pdir}*" -delete 2>/dev/null || true
        done
        # Remove heavy CJK/EBCDIC Encode tables and unused corelist/test modules
        find "${PERL_LIB}" -name 'CoreList*' -delete 2>/dev/null || true
        find "${PERL_LIB}" -name 'CPAN.pm' -delete 2>/dev/null || true
        find "${PERL_LIB}" -name 'perldoc*' -delete 2>/dev/null || true
        # Keep only primary perl binary (remove versioned duplicate if hardlink/copy)
        if [ -f "${SYSROOT}/usr/bin/perl5.38.2" ] && [ -f "${SYSROOT}/usr/bin/perl" ]; then
            rm -f "${SYSROOT}/usr/bin/perl5.38.2"
            ln -sf perl "${SYSROOT}/usr/bin/perl5.38.2"
        fi
        m68k-linux-gnu-strip --strip-unneeded "${SYSROOT}/usr/bin/perl" || true
        rm -f "${SYSROOT}/usr/bin/perldoc" "${SYSROOT}/usr/bin/perlbug" "${SYSROOT}/usr/bin/perlthanks" \
              "${SYSROOT}/usr/bin/cpan" "${SYSROOT}/usr/bin/corelist" "${SYSROOT}/usr/bin/prove" \
              "${SYSROOT}/usr/bin/pod2"* "${SYSROOT}/usr/bin/enc2xs" "${SYSROOT}/usr/bin/encguess" \
              "${SYSROOT}/usr/bin/h2ph" "${SYSROOT}/usr/bin/h2xs" "${SYSROOT}/usr/bin/instmodsh" \
              "${SYSROOT}/usr/bin/libnetcfg" "${SYSROOT}/usr/bin/piconv" "${SYSROOT}/usr/bin/pl2pm" \
              "${SYSROOT}/usr/bin/ptar"* "${SYSROOT}/usr/bin/shasum" "${SYSROOT}/usr/bin/splain" \
              "${SYSROOT}/usr/bin/streamzip" "${SYSROOT}/usr/bin/xsubpp" "${SYSROOT}/usr/bin/zipdetails"
        echo "[PERL] Remaining files in ${PERL_LIB}: $(find "${PERL_LIB}" -type f | wc -l)"
    fi
    touch "${SYSROOT}/.stamp_extra_perl"
fi

# 6. autoconf 2.72
if [ ! -f "${SYSROOT}/.stamp_extra_autoconf" ]; then
    echo "=== [6/8] Building autoconf 2.72 ==="
    download_and_extract "autoconf-2.72" "https://ftp.gnu.org/gnu/autoconf/autoconf-2.72.tar.xz"
    rm -rf "${BLD_DIR}/autoconf-2.72"
    mkdir -p "${BLD_DIR}/autoconf-2.72"
    (
        cd "${BLD_DIR}/autoconf-2.72"
        PERL=/usr/bin/perl M4=/usr/bin/m4 \
        "${SRC_DIR}/autoconf-2.72/configure" --prefix=/usr
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
        rm -rf "${SYSROOT}/usr/share/man" "${SYSROOT}/usr/share/info" "${SYSROOT}/usr/share/doc/autoconf"
    )
    touch "${SYSROOT}/.stamp_extra_autoconf"
fi

# 7. automake 1.16.5
if [ ! -f "${SYSROOT}/.stamp_extra_automake" ]; then
    echo "=== [7/8] Building automake 1.16.5 ==="
    download_and_extract "automake-1.16.5" "https://ftp.gnu.org/gnu/automake/automake-1.16.5.tar.xz"
    rm -rf "${BLD_DIR}/automake-1.16.5"
    mkdir -p "${BLD_DIR}/automake-1.16.5"
    (
        cd "${BLD_DIR}/automake-1.16.5"
        PERL=/usr/bin/perl M4=/usr/bin/m4 \
        "${SRC_DIR}/automake-1.16.5/configure" --prefix=/usr
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
        rm -rf "${SYSROOT}/usr/share/man" "${SYSROOT}/usr/share/info" "${SYSROOT}/usr/share/doc/automake"
    )
    touch "${SYSROOT}/.stamp_extra_automake"
fi

# 8. libtool 2.4.7
if [ ! -f "${SYSROOT}/.stamp_extra_libtool" ]; then
    echo "=== [8/8] Building libtool 2.4.7 ==="
    download_and_extract "libtool-2.4.7" "https://ftp.gnu.org/gnu/libtool/libtool-2.4.7.tar.xz"
    rm -rf "${BLD_DIR}/libtool-2.4.7"
    mkdir -p "${BLD_DIR}/libtool-2.4.7"
    (
        cd "${BLD_DIR}/libtool-2.4.7"
        CC="${SYS_CC}" CFLAGS="${SYS_CFLAGS}" LDFLAGS="${SYS_LDFLAGS}" \
        M4=/usr/bin/m4 SED=/usr/bin/sed GREP=/usr/bin/grep \
        "${SRC_DIR}/libtool-2.4.7/configure" \
            --build="${BUILD_TRIPLET}" --host="${HOST_TRIPLET}" --prefix=/usr \
            --disable-ltdl-install
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}"
        rm -rf "${SYSROOT}/usr/share/man" "${SYSROOT}/usr/share/info" "${SYSROOT}/usr/share/doc/libtool"
        # Normalize any cross-toolchain references inside installed libtool script for native guest use
        if [ -f "${SYSROOT}/usr/bin/libtool" ]; then
            sed -i \
                -e "s|--sysroot=${SYSROOT}||g" \
                -e "s|-B${SYSROOT}/usr/lib||g" \
                -e "s|-L${SYSROOT}/usr/lib||g" \
                -e "s|-L${SYSROOT}/lib||g" \
                -e "s|-isystem ${SYSROOT}/usr/include||g" \
                -e "s|${SYSROOT}/usr/lib|/usr/lib|g" \
                -e "s|${SYSROOT}/lib|/lib|g" \
                -e "s|/usr/m68k-linux-gnu/bin/ld|/usr/bin/ld|g" \
                -e "s|m68k-linux-gnu-g++|/usr/bin/g++|g" \
                -e "s|m68k-linux-gnu-gfortran|/usr/bin/gfortran|g" \
                -e "s|m68k-linux-gnu-gcc|/usr/bin/gcc|g" \
                -e "s|m68k-linux-gnu-ld|/usr/bin/ld|g" \
                -e "s|m68k-linux-gnu-ar|/usr/bin/ar|g" \
                -e "s|m68k-linux-gnu-ranlib|/usr/bin/ranlib|g" \
                -e "s|m68k-linux-gnu-nm|/usr/bin/nm|g" \
                -e "s|m68k-linux-gnu-strip|/usr/bin/strip|g" \
                -e "s|m68k-linux-gnu-objdump|/usr/bin/objdump|g" \
                -e "s|/usr/bin//usr/bin/|/usr/bin/|g" \
                -e 's|"/bin/sed|"/usr/bin/sed|g' \
                -e 's| /bin/sed| /usr/bin/sed|g' \
                -e 's|"/bin/grep|"/usr/bin/grep|g' \
                "${SYSROOT}/usr/bin/libtool"
        fi
        if [ -f "${SYSROOT}/usr/bin/libtoolize" ]; then
            sed -i \
                -e 's|"/bin/sed|"/usr/bin/sed|g' \
                -e 's| /bin/sed| /usr/bin/sed|g' \
                -e 's|"/bin/grep|"/usr/bin/grep|g' \
                "${SYSROOT}/usr/bin/libtoolize"
        fi
    )
    touch "${SYSROOT}/.stamp_extra_libtool"
fi

# Ensure standard POSIX utilities referenced via /bin/<tool> exist as relative symlinks
for u in sed grep rm cat cp mv ln mkdir chmod dd echo pwd uname true false env; do
    [ -e "${SYSROOT}/usr/bin/${u}" ] && ln -sf "../usr/bin/${u}" "${SYSROOT}/bin/${u}"
done

# Verify installed scripts have native paths and check budgets
echo "=== Verifying autotools scripts & sysroot budgets ==="
for s in autoconf autoheader autom4te autoreconf autoscan autoupdate ifnames automake aclocal libtool libtoolize; do
    p="${SYSROOT}/usr/bin/${s}"
    if [ -f "${p}" ]; then
        head -n 1 "${p}" | grep -Eq '^#!(/usr/bin/perl|/bin/sh|/usr/bin/env)' || {
            echo "WARN: unexpected shebang in ${p}: $(head -n 1 "${p}")"
        }
    fi
done

TOTAL_SYSROOT="$(find "${SYSROOT}" -maxdepth 10 | wc -l)"
SYSROOT_SZ="$(du -sh "${SYSROOT}" | awk '{print $1}')"
echo "[BUDGET] build/m68k-sysroot entries=${TOTAL_SYSROOT} (limit < 12500), size=${SYSROOT_SZ} (limit < 340M)"
if [ "${TOTAL_SYSROOT}" -ge 12500 ]; then
    echo "ERROR: sysroot entry count ${TOTAL_SYSROOT} >= 12500!"
    exit 1
fi
echo "=== build_gnu_extras.sh COMPLETE ==="
