#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="${ROOT}/posix_gnu/x11_wayland"
SYSROOT="${ROOT}/build/m68k-sysroot"
CC="m68k-linux-gnu-gcc"
AR="m68k-linux-gnu-ar"

# Ensure updated mesa_pv.h is installed in sysroot first
bash "${ROOT}/posix_gnu/recipes/build_mesa3d.sh"

BASE_FLAGS="-m68060 -O2 -g0 -fPIC -std=gnu11 -Wall -Wextra -Wno-unused-parameter -U_TIME_BITS -U_FILE_OFFSET_BITS -U_FORTIFY_SOURCE -D_GNU_SOURCE -D__AMIGAOS68K_POSIX__ -I${SRC}/include -I${SRC}/common -I${ROOT}/pascal/ide -I${ROOT}/ndk/include_ext -I${ROOT}/posix_gnu/mesa3d/include"

mkdir -p "${SYSROOT}/usr/include/X11/extensions" \
         "${SYSROOT}/usr/lib/pkgconfig" "${SYSROOT}/lib" "${SYSROOT}/usr/lib" "${SYSROOT}/usr/bin"

BLD="/tmp/x11wl_bld"
rm -rf "${BLD}"
mkdir -p "${BLD}"

echo "=== [X11/Wayland] Installing headers ==="
cp -f "${SRC}/include/X11/"*.h "${SYSROOT}/usr/include/X11/"
cp -f "${SRC}/include/X11/extensions/"*.h "${SYSROOT}/usr/include/X11/extensions/"
cp -f "${SRC}/include/"*.h "${SYSROOT}/usr/include/"
cp -f "${SRC}/common/aix_disp_out.h" "${SYSROOT}/usr/include/"

echo "=== [X11/Wayland] Compiling library objects ==="
${CC} --sysroot="${SYSROOT}" ${BASE_FLAGS} -c "${ROOT}/ndk/libamiga/amiga_elf_bridge.c" -o "${BLD}/amiga_elf_bridge.o"
${CC} --sysroot="${SYSROOT}" ${BASE_FLAGS} -c "${SRC}/common/aix_disp_out.c"           -o "${BLD}/aix_disp_out.o"
${CC} --sysroot="${SYSROOT}" ${BASE_FLAGS} -c "${SRC}/src/x11_client.c"                -o "${BLD}/x11_client.o"
${CC} --sysroot="${SYSROOT}" ${BASE_FLAGS} -c "${SRC}/src/x11_ext.c"                   -o "${BLD}/x11_ext.o"
${CC} --sysroot="${SYSROOT}" ${BASE_FLAGS} -c "${SRC}/src/wayland_wire.c"              -o "${BLD}/wayland_wire.o"
${CC} --sysroot="${SYSROOT}" ${BASE_FLAGS} -c "${SRC}/src/wayland_client.c"            -o "${BLD}/wayland_client.o"
${CC} --sysroot="${SYSROOT}" ${BASE_FLAGS} -c "${SRC}/src/wayland_server.c"            -o "${BLD}/wayland_server.o"
${CC} --sysroot="${SYSROOT}" ${BASE_FLAGS} -c "${SRC}/src/wayland_egl.c"               -o "${BLD}/wayland_egl.o"

install_lib() {
    local base="$1" soname="$2" full="$3" extra_link="$4"
    shift 4
    ${AR} rcs "${SYSROOT}/usr/lib/lib${base}.a" "$@"
    ${CC} --sysroot="${SYSROOT}" -shared -Wl,-soname,"${soname}" "$@" ${extra_link} -o "${SYSROOT}/lib/${full}"
    ln -sf "${full}" "${SYSROOT}/lib/${soname}"
    ln -sf "${soname}" "${SYSROOT}/lib/lib${base}.so"
    ln -sf "../../lib/${full}" "${SYSROOT}/usr/lib/${full}"
    ln -sf "${full}" "${SYSROOT}/usr/lib/${soname}"
    ln -sf "${soname}" "${SYSROOT}/usr/lib/lib${base}.so"
}

echo "=== [X11/Wayland] Linking shared + static libraries ==="
install_lib X11 libX11.so.6 libX11.so.6.4.0 "-lc" "${BLD}/x11_client.o"
install_lib Xext libXext.so.6 libXext.so.6.4.0 "-L${SYSROOT}/lib -lX11 -lc" "${BLD}/x11_ext.o"
install_lib Xrandr libXrandr.so.2 libXrandr.so.2.2.0 "-L${SYSROOT}/lib -lX11 -lc" "${BLD}/x11_ext.o"
install_lib Xrender libXrender.so.1 libXrender.so.1.3.0 "-L${SYSROOT}/lib -lX11 -lc" "${BLD}/x11_ext.o"
install_lib wayland-client libwayland-client.so.0 libwayland-client.so.0.22.0 "-lc" "${BLD}/wayland_wire.o" "${BLD}/wayland_client.o"
install_lib wayland-server libwayland-server.so.0 libwayland-server.so.0.22.0 "-lc" "${BLD}/wayland_wire.o" "${BLD}/wayland_server.o"
install_lib wayland-egl libwayland-egl.so.1 libwayland-egl.so.1.22.0 "-L${SYSROOT}/lib -lwayland-client -lGL -lm -lc" "${BLD}/wayland_egl.o"

# Helper archive for XaiX / aixwayland servers
${AR} rcs "${SYSROOT}/usr/lib/libaix_disp_out.a" "${BLD}/aix_disp_out.o" "${BLD}/amiga_elf_bridge.o"

echo "=== [X11/Wayland] Writing pkg-config files ==="
for spec in \
    "x11:X11 Core Client Library (AmI x64 native 68k):1.8.7:-lX11" \
    "xext:X11 Extensions (MIT-SHM):1.3.5:-lXext -lX11" \
    "xrandr:X11 RandR Extension:1.5.4:-lXrandr -lX11" \
    "xrender:X11 Render Extension:0.9.11:-lXrender -lX11" \
    "wayland-client:Wayland Client Library (AmI x64 native 68k):1.22.0:-lwayland-client" \
    "wayland-server:Wayland Server Library (AmI x64 native 68k):1.22.0:-lwayland-server" \
    "wayland-egl:Wayland EGL Mesa3D Library (AmI x64 native 68k):1.22.0:-lwayland-egl -lwayland-client -lGL -lm"; do
    IFS=: read -r nm desc ver libs <<< "${spec}"
    cat > "${SYSROOT}/usr/lib/pkgconfig/${nm}.pc" <<EOF
prefix=/usr
exec_prefix=\${prefix}
libdir=\${exec_prefix}/lib
includedir=\${prefix}/include

Name: ${nm}
Description: ${desc}
Version: ${ver}
Libs: -L\${libdir} ${libs}
Cflags: -I\${includedir}
EOF
done

echo "[DONE] X11 & Wayland native 68k libraries installed into build/m68k-sysroot."

echo "=== [X11/Wayland] Building servers and client apps ==="
APP_FLAGS="-m68060 -O2 -g0 -std=gnu11 -Wall -Wextra -Wno-unused-parameter -U_TIME_BITS -U_FILE_OFFSET_BITS -U_FORTIFY_SOURCE -D_GNU_SOURCE -D__AMIGAOS68K_POSIX__ -I${SRC}/include -I${SRC}/common -I${ROOT}/ndk/include_ext -I${ROOT}/posix_gnu/mesa3d/include"
STRIP="m68k-linux-gnu-strip"

${CC} --sysroot="${SYSROOT}" ${APP_FLAGS} "${SRC}/apps/x11/xaix_server.c" \
    -L"${SYSROOT}/usr/lib" -L"${SYSROOT}/lib" -laix_disp_out -lm -o "${SYSROOT}/usr/bin/XaiX"
${STRIP} "${SYSROOT}/usr/bin/XaiX"
ln -sf XaiX "${SYSROOT}/usr/bin/X"
ln -sf XaiX "${SYSROOT}/usr/bin/Xorg"

${CC} --sysroot="${SYSROOT}" ${APP_FLAGS} "${SRC}/apps/wayland/aixwayland.c" \
    -L"${SYSROOT}/usr/lib" -L"${SYSROOT}/lib" -lwayland-server -laix_disp_out -lm -o "${SYSROOT}/usr/bin/aixwayland"
${STRIP} "${SYSROOT}/usr/bin/aixwayland"
ln -sf aixwayland "${SYSROOT}/usr/bin/weston"

for app in xclock xeyes xterm; do
    ${CC} --sysroot="${SYSROOT}" ${APP_FLAGS} "${SRC}/apps/x11/${app}.c" \
        -L"${SYSROOT}/usr/lib" -L"${SYSROOT}/lib" -lX11 -lm -o "${SYSROOT}/usr/bin/${app}"
    ${STRIP} "${SYSROOT}/usr/bin/${app}"
done

${CC} --sysroot="${SYSROOT}" ${APP_FLAGS} "${SRC}/apps/x11/xdpyinfo.c" \
    -L"${SYSROOT}/usr/lib" -L"${SYSROOT}/lib" -lX11 -laix_disp_out -o "${SYSROOT}/usr/bin/xdpyinfo"
${STRIP} "${SYSROOT}/usr/bin/xdpyinfo"

${CC} --sysroot="${SYSROOT}" ${APP_FLAGS} "${SRC}/apps/x11/glxgears.c" \
    -L"${SYSROOT}/usr/lib" -L"${SYSROOT}/lib" -lXext -lX11 -lGL -lm -o "${SYSROOT}/usr/bin/glxgears"
${STRIP} "${SYSROOT}/usr/bin/glxgears"

${CC} --sysroot="${SYSROOT}" ${APP_FLAGS} "${SRC}/apps/wayland/wl_demo.c" \
    -L"${SYSROOT}/usr/lib" -L"${SYSROOT}/lib" -lwayland-egl -lwayland-client -lGL -lm -o "${SYSROOT}/usr/bin/wl-demo"
${STRIP} "${SYSROOT}/usr/bin/wl-demo"

${CC} --sysroot="${SYSROOT}" ${APP_FLAGS} "${SRC}/apps/wayland/wl_clock.c" \
    -L"${SYSROOT}/usr/lib" -L"${SYSROOT}/lib" -lwayland-client -lm -o "${SYSROOT}/usr/bin/wl-clock"
${STRIP} "${SYSROOT}/usr/bin/wl-clock"

${CC} --sysroot="${SYSROOT}" ${APP_FLAGS} "${SRC}/apps/wayland/wl_info.c" \
    -L"${SYSROOT}/usr/lib" -L"${SYSROOT}/lib" -lwayland-client -laix_disp_out -o "${SYSROOT}/usr/bin/wl-info"
${STRIP} "${SYSROOT}/usr/bin/wl-info"

echo "[DONE] Built XaiX, aixwayland, xclock, xeyes, glxgears, xterm, xdpyinfo, wl-demo, wl-clock, wl-info."
