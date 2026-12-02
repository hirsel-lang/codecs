#!/bin/sh
# Usage: build-reference.sh OUTPUT_DIR
set -eu
out=$1
llvm=${LLVM_SYS_231_PREFIX:?set LLVM_SYS_231_PREFIX to the pinned LLVM tree}
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
archive="$stage/libwebp.tar.gz"
if [ -n "${WEBP_TARBALL:-}" ]; then
    cp "$WEBP_TARBALL" "$archive"
else
    curl -fsSL https://storage.googleapis.com/downloads.webmproject.org/releases/webp/libwebp-1.6.0.tar.gz -o "$archive"
fi
printf '%s  %s\n' e4ab7009bf0629fd11982d4c2aa83964cf244cffba7347ecd39019a9e38c4564 "$archive" |
    sha256sum --check
tar -xf "$archive" -C "$stage"
source="$stage/libwebp-1.6.0"
(
    cd "$source"
    CC="$llvm/bin/clang" CFLAGS="-O2 -DNDEBUG" ./configure \
        --disable-shared --enable-static --disable-libwebpmux --enable-libwebpdemux
    make -j "${HIRSEL_JOBS:-2}" -C sharpyuv
    make -j "${HIRSEL_JOBS:-2}" -C src
)
mkdir -p "$out/include"
cp -R "$source/src/webp" "$out/include/"
cp "$source/src/demux/.libs/libwebpdemux.a" "$source/src/.libs/libwebp.a" \
    "$source/sharpyuv/.libs/libsharpyuv.a" "$out/"
