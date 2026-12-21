#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
compiler=${HIRSEL:-hirsel}
zig=${ZIG:-zig}
objcopy=${LLVM_OBJCOPY:-llvm-objcopy}
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT

"$compiler" inspect . --foreign-header hirsel.ai/image_webp@1/native > "$stage/native.h"
"$compiler" inspect . --foreign-abi hirsel.ai/image_webp@1/native > "$stage/abi.txt"
archive="$stage/libwebp.tar.gz"
if [[ -n ${WEBP_TARBALL:-} ]]; then
    cp "$WEBP_TARBALL" "$archive"
else
    curl -fsSL https://storage.googleapis.com/downloads.webmproject.org/releases/webp/libwebp-1.6.0.tar.gz -o "$archive"
fi
printf '%s  %s\n' e4ab7009bf0629fd11982d4c2aa83964cf244cffba7347ecd39019a9e38c4564 "$archive" |
    sha256sum --check
tar -xf "$archive" -C "$stage"
source="$stage/libwebp-1.6.0"
flags=(-O2 -msimd128 -mno-relaxed-simd -ffp-contract=off -DNDEBUG "-ffile-prefix-map=$stage=.")
(
    cd "$source"
    CC="$zig cc -target wasm32-wasi" AR="$zig ar" RANLIB="$zig ranlib" CFLAGS="${flags[*]}" \
        ./configure --host=wasm32-unknown-wasi --disable-threading --disable-shared \
        --enable-static --disable-libwebpmux --enable-libwebpdemux
    make -j "${HIRSEL_MAX_JOBS:-2}" -C sharpyuv
    make -j "${HIRSEL_MAX_JOBS:-2}" -C src
)
"$zig" cc -target wasm32-wasi "${flags[@]}" -mexec-model=reactor -std=c11 \
    -I "$stage" -I "$source/src" hirsel_webp.c "$source/src/demux/.libs/libwebpdemux.a" \
    "$source/src/.libs/libwebp.a" "$source/sharpyuv/.libs/libsharpyuv.a" \
    -Wl,--strip-all -Wl,-z,stack-size=524288 \
    -Wl,--export=hwebp_loan_area -Wl,--export=hwebp_decode \
    -Wl,--export=hwebp_decode_animation -Wl,--export=hwebp_encode -o "$stage/webp.wasm"
"$objcopy" --add-section="hirsel_abi=$stage/abi.txt" "$stage/webp.wasm"
pin=$(sha256sum "$stage/webp.wasm" | cut -d' ' -f1)
sed -E "s/(sha256: \")[0-9a-f]{64}/\1$pin/" hirsel.hdata > "$stage/hirsel.hdata"
cp "$stage/webp.wasm" webp.wasm
cp "$stage/hirsel.hdata" hirsel.hdata
