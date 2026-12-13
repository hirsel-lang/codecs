#!/bin/sh
# Usage: build-reference.sh OUTPUT_DIR
set -eu
out=$1
llvm=${LLVM_SYS_231_PREFIX:?set LLVM_SYS_231_PREFIX to the pinned LLVM tree}
src=$(mktemp -d /tmp/ref-libyuv.XXXXXX)
stage=$(mktemp -d)
trap 'rm -rf "$stage" "$src"' EXIT
revision=525a3a3c726caf41c1e407c040b698cbb45e188c
git -C "$src" init --quiet
git -C "$src" fetch --quiet --depth=1 https://chromium.googlesource.com/libyuv/libyuv "$revision"
git -C "$src" -c tar.umask=0002 archive --format=tar "$revision" > "$stage/libyuv.tar"
printf '%s  %s\n' 0df0780ea3c7695385a7e003b4e08f2b4150d1e52781b723602a8adf85f83c29 "$stage/libyuv.tar" |
    sha256sum --check --status
tar -xf "$stage/libyuv.tar" -C "$src"
cmake -S "$src" -B "$stage/build" -G Ninja \
    -DCMAKE_C_COMPILER="$llvm/bin/clang" -DCMAKE_CXX_COMPILER="$llvm/bin/clang++" \
    -DCMAKE_CXX_FLAGS="-O3 -DNDEBUG -DLIBYUV_UNLIMITED_BT709" \
    -DLIBYUV_DISABLE_JPEG=ON -DCAN_COMPILE_SME=OFF
cmake --build "$stage/build" --target yuv --parallel "${HIRSEL_JOBS:-2}"
mkdir -p "$out"
cp "$stage/build/libyuv.a" "$out/"
cp -R "$src/include" "$out/"
