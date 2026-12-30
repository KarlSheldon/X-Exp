#!/bin/sh
set -eu
cd "$(dirname "$0")"

if command -v m68k-amigaos-gcc >/dev/null 2>&1; then
    make amiga
else
    DOCKER_IMAGE="${AMIGA_GCC_IMAGE:-amigadev/crosstools:m68k-amigaos}"
    echo "Cross-compiling AmiGimp 3.2 (Amiga 68060) using Docker image: $DOCKER_IMAGE"
    docker run --rm \
        -u "$(id -u):$(id -g)" \
        -v "$PWD:/work" \
        -w /work \
        "$DOCKER_IMAGE" \
        make amiga
fi

make icon assets
ls -lh build/amiga/AmiGimp build/amiga/AmiGimp.info
