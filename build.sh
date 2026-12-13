#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Builds Ptolemy Dock with Retro68 in Docker into a new folder: PtolemyDock.bin (MacBinary, both forks),
# PtolemyDock.pef (the code alone) and PtolemyDock.dsk (an 800K HFS disk with the application).
#   sh build.sh OUTPUT-FOLDER
set -eu
cd "$(dirname "$0")"
dest=${1:?usage: sh build.sh OUTPUT-FOLDER}
mkdir "$dest"
dest=$(cd "$dest" && pwd)
docker run --rm --network none --platform linux/amd64 -v "$PWD:/src:ro" -v "$dest:/out" \
  ghcr.io/autc04/retro68@sha256:dd923969100f408943f73c9618b3c7628686aae819583eecb0ddd1837da6943c /bin/sh -ec '
    export SOURCE_DATE_EPOCH=1704067200 TZ=UTC LC_ALL=C
    cmake -S /src -B /tmp/build -DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retrocarbon.toolchain.cmake
    cmake --build /tmp/build -j1
    cp /tmp/build/PtolemyDock.bin /tmp/build/PtolemyDock.pef /tmp/build/PtolemyDock.dsk /out/'
ls -l "$dest"
