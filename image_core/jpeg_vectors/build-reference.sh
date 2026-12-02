#!/bin/sh
# Usage: build-reference.sh OUTPUT_DIR
set -eu
out=$1
llvm=${LLVM_SYS_231_PREFIX:?set LLVM_SYS_231_PREFIX to the pinned LLVM tree}
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
version=3.2.1
archive="$stage/libjpeg-turbo.tar.gz"
curl -fsSL "https://codeload.github.com/libjpeg-turbo/libjpeg-turbo/tar.gz/refs/tags/$version" -o "$archive"
printf '%s  %s\n' 6f5819c51649bce2571a23b1b0cd41eae2f57fc3f8908c7ec9e7047efb65ca13 "$archive" |
    sha256sum --check --status
tar -xf "$archive" -C "$stage"
source="$stage/libjpeg-turbo-$version"
cmake -S "$source" -B "$stage/build" -G Ninja \
    -DCMAKE_C_COMPILER="$llvm/bin/clang" -DCMAKE_BUILD_TYPE=Release \
    -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_TURBOJPEG=OFF -DWITH_TOOLS=OFF -DWITH_TESTS=OFF
cmake --build "$stage/build" --target jpeg-static --parallel "${HIRSEL_JOBS:-2}"
mkdir -p "$out"
cp "$stage/build/jconfig.h" "$stage/build/libjpeg.a" \
    "$source/src/jpeglib.h" "$source/src/jmorecfg.h" "$source/src/jerror.h" "$out/"
cp -R "$source/testimages" "$out/"
