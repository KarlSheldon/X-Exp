#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="${ROOT}/posix_gnu/mesa3d"
SYSROOT="${ROOT}/build/m68k-sysroot"
CC="m68k-linux-gnu-gcc"
AR="m68k-linux-gnu-ar"
STRIP="m68k-linux-gnu-strip"
BASE_FLAGS="-m68060 -O2 -g0 -fPIC -std=gnu11 -Wall -Wextra -Wno-unused-parameter -U_TIME_BITS -U_FILE_OFFSET_BITS -U_FORTIFY_SOURCE -D_GNU_SOURCE -I${SRC}/include"

mkdir -p "${SYSROOT}/usr/include/GL" "${SYSROOT}/usr/include/EGL" \
         "${SYSROOT}/usr/include/GLES2" "${SYSROOT}/usr/include/GLES3" \
         "${SYSROOT}/usr/include/vulkan" "${SYSROOT}/usr/include/mesa" \
         "${SYSROOT}/usr/lib/pkgconfig" "${SYSROOT}/lib" "${SYSROOT}/usr/bin"

BLD="/tmp/mesa3d_bld"
rm -rf "${BLD}"
mkdir -p "${BLD}"

echo "=== [Mesa3D] Installing headers ==="
cp -f "${SRC}/include/mesa/mesa_pv.h"  "${SYSROOT}/usr/include/mesa/"
cp -f "${SRC}/include/GL/gl.h"         "${SYSROOT}/usr/include/GL/"
cp -f "${SRC}/include/GL/glx.h"        "${SYSROOT}/usr/include/GL/"
cp -f "${SRC}/include/EGL/egl.h"       "${SYSROOT}/usr/include/EGL/"
cp -f "${SRC}/include/GLES2/gl2.h"     "${SYSROOT}/usr/include/GLES2/"
cp -f "${SRC}/include/GLES3/gl3.h"     "${SYSROOT}/usr/include/GLES3/"
cp -f "${SRC}/include/vulkan/vulkan.h" "${SYSROOT}/usr/include/vulkan/"

echo "=== [Mesa3D] Compiling objects ==="
${CC} --sysroot="${SYSROOT}" ${BASE_FLAGS} -c "${SRC}/mesa_core.c"     -o "${BLD}/mesa_core.o"
${CC} --sysroot="${SYSROOT}" ${BASE_FLAGS} -c "${SRC}/mesa_gl.c"       -o "${BLD}/mesa_gl.o"
${CC} --sysroot="${SYSROOT}" ${BASE_FLAGS} -c "${SRC}/mesa_egl_gles.c" -o "${BLD}/mesa_egl_gles.o"
${CC} --sysroot="${SYSROOT}" ${BASE_FLAGS} -c "${SRC}/mesa_vulkan.c"   -o "${BLD}/mesa_vulkan.o"

echo "=== [Mesa3D] Linking shared + static libraries ==="
# libGL (includes mesa_core + mesa_gl)
${AR} rcs "${SYSROOT}/usr/lib/libGL.a" "${BLD}/mesa_core.o" "${BLD}/mesa_gl.o"
${CC} --sysroot="${SYSROOT}" -shared -Wl,-soname,libGL.so.1 \
    "${BLD}/mesa_core.o" "${BLD}/mesa_gl.o" -lm -o "${SYSROOT}/lib/libGL.so.1.2.0"
ln -sf libGL.so.1.2.0 "${SYSROOT}/lib/libGL.so.1"
ln -sf libGL.so.1 "${SYSROOT}/lib/libGL.so"
ln -sf ../../lib/libGL.so.1.2.0 "${SYSROOT}/usr/lib/libGL.so.1.2.0"
ln -sf libGL.so.1.2.0 "${SYSROOT}/usr/lib/libGL.so.1"
ln -sf libGL.so.1 "${SYSROOT}/usr/lib/libGL.so"

# libGLESv2 (shares unified GL/GLES entry points)
${AR} rcs "${SYSROOT}/usr/lib/libGLESv2.a" "${BLD}/mesa_core.o" "${BLD}/mesa_gl.o"
${CC} --sysroot="${SYSROOT}" -shared -Wl,-soname,libGLESv2.so.2 \
    "${BLD}/mesa_core.o" "${BLD}/mesa_gl.o" -lm -o "${SYSROOT}/lib/libGLESv2.so.2.0.0"
ln -sf libGLESv2.so.2.0.0 "${SYSROOT}/lib/libGLESv2.so.2"
ln -sf libGLESv2.so.2 "${SYSROOT}/lib/libGLESv2.so"
ln -sf ../../lib/libGLESv2.so.2.0.0 "${SYSROOT}/usr/lib/libGLESv2.so.2.0.0"
ln -sf libGLESv2.so.2.0.0 "${SYSROOT}/usr/lib/libGLESv2.so.2"
ln -sf libGLESv2.so.2 "${SYSROOT}/usr/lib/libGLESv2.so"

# libEGL
${AR} rcs "${SYSROOT}/usr/lib/libEGL.a" "${BLD}/mesa_egl_gles.o"
${CC} --sysroot="${SYSROOT}" -shared -Wl,-soname,libEGL.so.1 \
    "${BLD}/mesa_egl_gles.o" -L"${SYSROOT}/lib" -lGL -lm -o "${SYSROOT}/lib/libEGL.so.1.0.0"
ln -sf libEGL.so.1.0.0 "${SYSROOT}/lib/libEGL.so.1"
ln -sf libEGL.so.1 "${SYSROOT}/lib/libEGL.so"
ln -sf ../../lib/libEGL.so.1.0.0 "${SYSROOT}/usr/lib/libEGL.so.1.0.0"
ln -sf libEGL.so.1.0.0 "${SYSROOT}/usr/lib/libEGL.so.1"
ln -sf libEGL.so.1 "${SYSROOT}/usr/lib/libEGL.so"

# libvulkan
${AR} rcs "${SYSROOT}/usr/lib/libvulkan.a" "${BLD}/mesa_core.o" "${BLD}/mesa_vulkan.o"
${CC} --sysroot="${SYSROOT}" -shared -Wl,-soname,libvulkan.so.1 \
    "${BLD}/mesa_core.o" "${BLD}/mesa_vulkan.o" -lm -o "${SYSROOT}/lib/libvulkan.so.1.3.296"
ln -sf libvulkan.so.1.3.296 "${SYSROOT}/lib/libvulkan.so.1"
ln -sf libvulkan.so.1 "${SYSROOT}/lib/libvulkan.so"
ln -sf ../../lib/libvulkan.so.1.3.296 "${SYSROOT}/usr/lib/libvulkan.so.1.3.296"
ln -sf libvulkan.so.1.3.296 "${SYSROOT}/usr/lib/libvulkan.so.1"
ln -sf libvulkan.so.1 "${SYSROOT}/usr/lib/libvulkan.so"

echo "=== [Mesa3D] Building mesa3dinfo (glxinfo / vulkaninfo) ==="
${CC} --sysroot="${SYSROOT}" -m68060 -O2 -g0 -std=gnu11 -U_TIME_BITS -U_FILE_OFFSET_BITS \
    -I"${SYSROOT}/usr/include" "${SRC}/mesa3dinfo.c" \
    -L"${SYSROOT}/usr/lib" -lEGL -lGL -lvulkan -lm \
    -o "${SYSROOT}/usr/bin/mesa3dinfo"
${STRIP} "${SYSROOT}/usr/bin/mesa3dinfo"
ln -sf mesa3dinfo "${SYSROOT}/usr/bin/glxinfo"
ln -sf mesa3dinfo "${SYSROOT}/usr/bin/vulkaninfo"

echo "=== [Mesa3D] Writing pkg-config files ==="
for spec in \
    "gl:OpenGL (Mesa 24.3 compat):24.3:-lGL -lm" \
    "glesv2:OpenGL ES 2.0/3.0 (Mesa 24.3 compat):3.0:-lGLESv2 -lm" \
    "egl:EGL 1.5 (Mesa 24.3 compat):1.5:-lEGL -lGL -lm" \
    "vulkan:Vulkan 1.3 (Mesa lavapipe/x64 bridge):1.3.296:-lvulkan -lm" \
    "mesa3d:Mesa 3D unified stack (GL/EGL/GLES/Vulkan):24.3:-lEGL -lGL -lvulkan -lm"; do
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

echo "[DONE] Mesa 3D (OpenGL 3.3 / EGL 1.5 / GLES 3.0 / Vulkan 1.3) installed into build/m68k-sysroot."
