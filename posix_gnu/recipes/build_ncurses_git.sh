#!/usr/bin/env bash
set -euo pipefail

# Build FULL GNU ncurses 6.5 (shared + static + widec + panel/menu/form + C++ +
# progs + pkg-config + compat aliases) AND upstream Git 2.47.1 (with OpenSSL 3,
# zlib, libcurl HTTPS smart-HTTP, INSTALL_SYMLINKS=1) for MC68060 in build/m68k-sysroot.
#
# Usage:
#   bash posix_gnu/recipes/build_ncurses_git.sh [ncurses|git|all]

MODE="${1:-all}"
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
         "${SYSROOT}/lib" "${SYSROOT}/etc" "${SRC_DIR}" "${BLD_DIR}"

HOST_TRIPLET="m68k-linux-gnu"
BUILD_TRIPLET="x86_64-linux-gnu"
BASE_FLAGS="-m68060 -O2 -g0 -U_TIME_BITS -U_FILE_OFFSET_BITS -U_FORTIFY_SOURCE"
SYS_LINK="-B${SYSROOT}/usr/lib -L${SYSROOT}/usr/lib -L${SYSROOT}/lib"
SYS_CC="m68k-linux-gnu-gcc ${BASE_FLAGS} --sysroot=${SYSROOT} ${SYS_LINK} -isystem ${SYSROOT}/usr/include"
SYS_CXX="m68k-linux-gnu-g++ ${BASE_FLAGS} --sysroot=${SYSROOT} ${SYS_LINK} -isystem ${SYSROOT}/usr/include"
SYS_CFLAGS="${BASE_FLAGS} --sysroot=${SYSROOT} -isystem ${SYSROOT}/usr/include"
SYS_LDFLAGS="${SYS_LINK}"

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

build_ncurses() {
    if [ -f "${SYSROOT}/.stamp_ncurses_full" ]; then
        echo "[SKIP] ncurses 6.5 full already built"
        return 0
    fi
    echo "=== [1/2] Building FULL GNU ncurses 6.5 (shared+static+widec+progs+pc+cxx) ==="
    download_and_extract "ncurses-6.5" "https://ftp.gnu.org/gnu/ncurses/ncurses-6.5.tar.gz"
    rm -rf "${BLD_DIR}/ncurses-6.5-full"
    mkdir -p "${BLD_DIR}/ncurses-6.5-full"
    (
        cd "${BLD_DIR}/ncurses-6.5-full"
        BUILD_CC="gcc" \
        CC="${SYS_CC}" \
        CXX="${SYS_CXX}" \
        AR="m68k-linux-gnu-ar" \
        RANLIB="m68k-linux-gnu-ranlib" \
        STRIP="m68k-linux-gnu-strip" \
        CFLAGS="${SYS_CFLAGS}" \
        CXXFLAGS="${SYS_CFLAGS}" \
        LDFLAGS="${SYS_LDFLAGS}" \
        PKG_CONFIG_LIBDIR="/usr/lib/pkgconfig" \
        ac_cv_header_iconv_h=yes \
        "${SRC_DIR}/ncurses-6.5/configure" \
            --build="${BUILD_TRIPLET}" \
            --host="${HOST_TRIPLET}" \
            --prefix=/usr \
            --with-shared \
            --with-normal \
            --without-debug \
            --without-ada \
            --without-manpages \
            --without-tests \
            --with-progs \
            --with-cxx-binding \
            --enable-widec \
            --enable-termcap \
            --enable-pc-files \
            --enable-ext-colors \
            --enable-ext-mouse \
            --enable-sigwinch \
            --with-pkg-config-libdir=/usr/lib/pkgconfig \
            --with-default-terminfo-dir=/usr/share/terminfo \
            --with-terminfo-dirs=/etc/terminfo:/usr/share/terminfo \
            --with-fallbacks=vt100,vt102,vt220,ansi,xterm,xterm-256color,dumb
        make -j"${JOBS}"
        make install DESTDIR="${SYSROOT}" INSTALL_PROG="/usr/bin/install -c"
    )

    # Strip installed binaries & shared libraries
    for p in tic toe infocmp tput tset clear tabs; do
        if [ -f "${SYSROOT}/usr/bin/${p}" ] && [ ! -L "${SYSROOT}/usr/bin/${p}" ]; then
            m68k-linux-gnu-strip --strip-unneeded "${SYSROOT}/usr/bin/${p}" || true
        fi
    done

    # Mirror shared libraries to /lib for fast ld-linux-m68k resolution & create non-wide compat symlinks
    for base in ncursesw panelw menuw formw; do
        for so in "${SYSROOT}/usr/lib/lib${base}.so.6.5"; do
            if [ -f "${so}" ]; then
                m68k-linux-gnu-strip --strip-unneeded "${so}" || true
                cp -f "${so}" "${SYSROOT}/lib/lib${base}.so.6.5"
                ln -sf "lib${base}.so.6.5" "${SYSROOT}/lib/lib${base}.so.6"
                ln -sf "lib${base}.so.6"   "${SYSROOT}/lib/lib${base}.so"
                ln -sf "../../lib/lib${base}.so.6.5" "${SYSROOT}/usr/lib/lib${base}.so.6.5"
                ln -sf "lib${base}.so.6.5" "${SYSROOT}/usr/lib/lib${base}.so.6"
                ln -sf "lib${base}.so.6"   "${SYSROOT}/usr/lib/lib${base}.so"
            fi
        done
    done
    # Non-wide & tinfo/termcap linker aliases (static + shared)
    for pair in "ncurses:ncursesw" "tinfo:ncursesw" "termcap:ncursesw" \
                "panel:panelw" "menu:menuw" "form:formw"; do
        dst="${pair%%:*}"
        src="${pair##*:}"
        if [ -e "${SYSROOT}/usr/lib/lib${src}.a" ]; then
            ln -sf "lib${src}.a" "${SYSROOT}/usr/lib/lib${dst}.a"
        fi
        if [ -e "${SYSROOT}/usr/lib/lib${src}.so" ]; then
            ln -sf "lib${src}.so" "${SYSROOT}/usr/lib/lib${dst}.so"
        fi
        if [ -e "${SYSROOT}/lib/lib${src}.so.6" ]; then
            ln -sf "lib${src}.so.6" "${SYSROOT}/lib/lib${dst}.so.6"
        fi
    done
    # Ensure ncursesw header aliases work under both <ncurses.h> and <ncursesw/ncurses.h>
    mkdir -p "${SYSROOT}/usr/include/ncursesw"
    for h in curses.h ncurses.h ncurses_dll.h term.h termcap.h term_entry.h eti.h panel.h menu.h form.h cursesapp.h cursesf.h cursesm.h cursesp.h cursesw.h cursslk.h etip.h; do
        if [ -f "${SYSROOT}/usr/include/${h}" ]; then
            ln -sf "../${h}" "${SYSROOT}/usr/include/ncursesw/${h}"
        fi
    done
    if [ -f "${SYSROOT}/usr/bin/ncursesw6-config" ]; then
        ln -sf ncursesw6-config "${SYSROOT}/usr/bin/ncurses6-config"
        sed -i "s|${SYSROOT}||g" "${SYSROOT}/usr/bin/ncursesw6-config"
    fi
    # Sanitize and alias pkg-config files
    for pc in "${SYSROOT}/usr/lib/pkgconfig/"*.pc; do
        case "$(basename "${pc}")" in
            ncursesw.pc|panelw.pc|menuw.pc|formw.pc|ncurses++w.pc)
                sanitize_pc_host_paths "${pc}"
                ;;
        esac
    done
    for pair in "ncurses:ncursesw" "tinfo:ncursesw" "termcap:ncursesw" \
                "panel:panelw" "menu:menuw" "form:formw"; do
        dst="${pair%%:*}"
        src="${pair##*:}"
        if [ -f "${SYSROOT}/usr/lib/pkgconfig/${src}.pc" ]; then
            ln -sf "${src}.pc" "${SYSROOT}/usr/lib/pkgconfig/${dst}.pc"
        fi
    done

    # Compile custom amiga/aixterm terminfo entry using host tic if available
    if command -v tic >/dev/null 2>&1; then
        cat > /tmp/amiga_ti.src <<'EOF'
amiga-aix|AmI x64 Amiga Console (VT100/ANSI + 8 colors),
	am, bce, msgr, xenl,
	colors#8, cols#80, it#8, lines#24, pairs#64,
	acsc=``aaffggiijjkkllmmnnooppqqrrssttuuvvwwxxyyzz{{||}}~~,
	bel=^G, blink=\E[5m, bold=\E[1m, clear=\E[H\E[2J,
	cr=^M, cub=\E[%p1%dD, cub1=^H, cud=\E[%p1%dB, cud1=^J,
	cuf=\E[%p1%dC, cuf1=\E[C, cup=\E[%i%p1%d;%p2%dH,
	cuu=\E[%p1%dA, cuu1=\E[A, dch=\E[%p1%dP, dch1=\E[P,
	dl=\E[%p1%dM, dl1=\E[M, ed=\E[J, el=\E[K, el1=\E[1K,
	home=\E[H, hpa=\E[%i%p1%dG, ht=^I, ich=\E[%p1%d@,
	il=\E[%p1%dL, il1=\E[L, ind=^J, kbs=^?, kcub1=\E[D,
	kcud1=\E[B, kcuf1=\E[C, kcuu1=\E[A, kdch1=\E[3~,
	kend=\E[4~, kf1=\EOP, kf2=\EOQ, kf3=\EOR, kf4=\EOS,
	kf5=\E[15~, kf6=\E[17~, kf7=\E[18~, kf8=\E[19~,
	kf9=\E[20~, kf10=\E[21~, kf11=\E[23~, kf12=\E[24~,
	khome=\E[1~, kich1=\E[2~, knp=\E[6~, kpp=\E[5~,
	op=\E[39;49m, rev=\E[7m, ri=\EM, rmacs=\E(B,
	rmcup=\E[?1049l, rmso=\E[27m, rmul=\E[24m,
	setab=\E[4%p1%dm, setaf=\E[3%p1%dm, sgr0=\E[0m,
	smacs=\E(0, smcup=\E[?1049h, smso=\E[7m, smul=\E[4m,
	vpa=\E[%i%p1%dd,
EOF
        tic -o "${SYSROOT}/usr/share/terminfo" /tmp/amiga_ti.src
        rm -f /tmp/amiga_ti.src
    fi

    rm -rf "${BLD_DIR}/ncurses-6.5-full"
    touch "${SYSROOT}/.stamp_ncurses_full"
    echo "[DONE] GNU ncurses 6.5 full installed."
}

build_git() {
    if [ -f "${SYSROOT}/.stamp_git" ]; then
        echo "[SKIP] git 2.47.1 already built"
        return 0
    fi
    echo "=== [2/2] Building upstream Git 2.47.1 (MC68060, OpenSSL+zlib+libcurl) ==="
    download_and_extract "git-2.47.1" "https://www.kernel.org/pub/software/scm/git/git-2.47.1.tar.xz"
    rm -rf "${BLD_DIR}/git-2.47.1"
    cp -a "${SRC_DIR}/git-2.47.1" "${BLD_DIR}/git-2.47.1"
    (
        cd "${BLD_DIR}/git-2.47.1"
        # Build with INSTALL_SYMLINKS=1 so libexec/git-core/* are symlinks (tiny PFS3 footprint!)
        # Note: libcurl.a in build/m68k-sysroot links mbedtls+nghttp2+brotli+zlib.
        make -j"${JOBS}" \
            CC="m68k-linux-gnu-gcc" \
            AR="m68k-linux-gnu-ar" \
            STRIP="m68k-linux-gnu-strip" \
            CFLAGS="${SYS_CFLAGS}" \
            LDFLAGS="${SYS_LDFLAGS}" \
            CURL_LIBCURL="-Wl,--start-group -lcurl -lnghttp2 -lmbedtls -lmbedx509 -lmbedcrypto -lbrotlidec -lbrotlicommon -lz -Wl,--end-group -lpthread -ldl -latomic -lm" \
            ZLIB_PATH="${SYSROOT}/usr" \
            OPENSSLDIR="${SYSROOT}/usr" \
            LIBC_CONTAINS_LIBINTL=YesPlease \
            NO_GETTEXT=YesPlease \
            NO_TCLTK=YesPlease \
            NO_PERL=YesPlease \
            NO_PYTHON=YesPlease \
            NO_EXPAT=YesPlease \
            NO_SYS_POLL_H= \
            NO_ICONV=YesPlease \
            NO_REGEX=NeedsStartEnd \
            NO_R_TO_GCC_LINKER=YesPlease \
            NO_CROSS_DIRECTORY_HARDLINKS=1 \
            INSTALL_SYMLINKS=1 \
            HAVE_DEV_TTY=YesPlease \
            NEEDS_LIBICONV= \
            NEEDS_RESOLV= \
            CSPRNG_METHOD=getrandom \
            FREAD_READS_DIRECTORIES=UnfortunatelyYes \
            SNPRINTF_RETURNS_BOGUS= \
            DEFAULT_EDITOR=memacs \
            DEFAULT_PAGER=less \
            uname_S=Linux \
            uname_M=m68k \
            uname_R=6.1.0 \
            prefix=/usr \
            all

        make install DESTDIR="${SYSROOT}" \
            CC="m68k-linux-gnu-gcc" \
            AR="m68k-linux-gnu-ar" \
            STRIP="m68k-linux-gnu-strip" \
            CFLAGS="${SYS_CFLAGS}" \
            LDFLAGS="${SYS_LDFLAGS}" \
            CURL_LIBCURL="-Wl,--start-group -lcurl -lnghttp2 -lmbedtls -lmbedx509 -lmbedcrypto -lbrotlidec -lbrotlicommon -lz -Wl,--end-group -lpthread -ldl -latomic -lm" \
            ZLIB_PATH="${SYSROOT}/usr" \
            OPENSSLDIR="${SYSROOT}/usr" \
            LIBC_CONTAINS_LIBINTL=YesPlease \
            NO_GETTEXT=YesPlease \
            NO_TCLTK=YesPlease \
            NO_PERL=YesPlease \
            NO_PYTHON=YesPlease \
            NO_EXPAT=YesPlease \
            NO_ICONV=YesPlease \
            NO_REGEX=NeedsStartEnd \
            NO_R_TO_GCC_LINKER=YesPlease \
            NO_CROSS_DIRECTORY_HARDLINKS=1 \
            INSTALL_SYMLINKS=1 \
            HAVE_DEV_TTY=YesPlease \
            NEEDS_LIBICONV= \
            NEEDS_RESOLV= \
            CSPRNG_METHOD=getrandom \
            FREAD_READS_DIRECTORIES=UnfortunatelyYes \
            DEFAULT_EDITOR=memacs \
            DEFAULT_PAGER=less \
            uname_S=Linux \
            uname_M=m68k \
            uname_R=6.1.0 \
            prefix=/usr
    )

    # Strip real binaries (skip symlinks)
    for f in "${SYSROOT}/usr/bin/git" "${SYSROOT}/usr/bin/git-shell" "${SYSROOT}/usr/bin/scalar" \
             "${SYSROOT}/usr/libexec/git-core/"*; do
        if [ -f "${f}" ] && [ ! -L "${f}" ]; then
            if file "${f}" | grep -q "ELF"; then
                m68k-linux-gnu-strip --strip-unneeded "${f}" || true
            fi
        fi
    done

    # Default system gitconfig tuned for AmI x64 / AmigaOS68k
    cat > "${SYSROOT}/etc/gitconfig" <<'EOF'
[core]
	editor = memacs
	pager = less -FRX
	autocrlf = false
	filemode = false
[init]
	defaultBranch = main
[safe]
	directory = *
[http]
	sslVerify = true
	sslCAInfo = /etc/ssl/certs/ca-fast.crt
[color]
	ui = auto
EOF

    rm -rf "${BLD_DIR}/git-2.47.1"
    touch "${SYSROOT}/.stamp_git"
    echo "[DONE] Git 2.47.1 installed."
}

case "${MODE}" in
    ncurses) build_ncurses ;;
    git)     build_git ;;
    all)     build_ncurses; build_git ;;
    *) echo "Usage: $0 [ncurses|git|all]" >&2; exit 2 ;;
esac
