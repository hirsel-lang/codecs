#!/bin/bash
# Rebuild the selected AV1 archive from its pinned upstream source.
set -euo pipefail

member=$1
shift
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root/$member"
compiler=${HIRSEL:-hirsel}
darwin_kit=
if [[ ${1:-} == --darwin ]]; then
    darwin_kit=$(cd "$2" && pwd)
    mkdir -p -- "$3"
    darwin_scratch=$(cd "$3" && pwd)
    shift 3
    . "$darwin_kit/foreign-env.sh"
    darwin_setup "$darwin_scratch"
else
    llvm=${LLVM_PREFIX:?set LLVM_PREFIX to the pinned LLVM tree}
    stage=$(mktemp -d)
fi
trap 'rm -rf "$stage"' EXIT

require() {
    local have=$1 want=$2
    [[ $have == "$want" ]] || { echo "need $want, found $have" >&2; exit 1; }
}

source_tree() {
    local name=$1 url=$2 tag=$3 commit=$4 checkout=$5
    if [[ -z $checkout ]]; then
        checkout="$stage/$name.git"
        git clone --quiet --bare --depth 1 --branch "$tag" "$url" "$checkout"
    fi
    require "$(git -C "$checkout" rev-parse "$tag^{commit}")" "$commit"
    mkdir "$stage/$name"
    git -C "$checkout" archive "$commit" | tar -xf - -C "$stage/$name"
}

target=${AV1_TARGET:-x86_64-unknown-linux-gnu}
sysroot=
case "$target" in
    x86_64-unknown-linux-gnu) archive_suffix= ;;
    aarch64-unknown-linux-gnu)
        archive_suffix=-aarch64
        sysroot=${AV1_AARCH64_SYSROOT:-/usr/aarch64-linux-gnu}
        ;;
    *) echo "Unsupported AV1 target: $target" >&2; exit 1 ;;
esac

export CC="$llvm/bin/clang" CXX="$llvm/bin/clang++"
export AR="$llvm/bin/llvm-ar" RANLIB="$llvm/bin/llvm-ranlib"
cflags=("--target=$target" -fno-ident "-ffile-prefix-map=$stage=.")
if [[ -n $sysroot ]]; then
    # A Hirsel program links no library that defines the outlined atomics.
    cflags+=("--sysroot=$sysroot" -mno-outline-atomics)
fi
if [[ -n $darwin_kit ]]; then
    export CC="$darwin_kit/darwin-cc" CXX="$darwin_kit/darwin-cxx"
    cflags=("-ffile-prefix-map=$stage=.")
fi
require "$(ninja --version)" 1.11.1
if [[ -z $darwin_kit && -z $sysroot ]]; then
    require "$(nasm -v | cut -d' ' -f3)" 2.16.01
fi
jobs=${HIRSEL_MAX_JOBS:-2}

build_decoder() {
    local meson cross=()
    if [[ -n ${MESON:-} ]]; then meson=("$MESON"); else meson=(uv tool run --from meson==1.9.1 meson); fi
    require "$("${meson[@]}" --version)" 1.9.1
    source_tree dav1d https://code.videolan.org/videolan/dav1d.git 1.5.5 \
        6c7bee685677fd997a431302be4fea8ea4017606 "${DAV1D_SOURCE:-}"
    if [[ -n $darwin_kit ]]; then
        ln -s "$llvm/bin/ld.lld" "$stage/ld64.lld"
        cat > "$stage/darwin.ini" <<CROSS
[binaries]
c = '$CC'
ar = '$AR'

[host_machine]
system = 'darwin'
cpu_family = 'aarch64'
cpu = '$darwin_arch'
endian = 'little'

[built-in options]
c_link_args = ['-mlinker-version=1267', '--ld-path=$stage/ld64.lld', '-L$darwin_kit/lib']
CROSS
        cross=(--cross-file "$stage/darwin.ini")
    else
        patch --quiet -d "$stage/dav1d" -p1 < dav1d-linux.patch
        if [[ -n $sysroot ]]; then
            cat > "$stage/linux.ini" <<CROSS
[binaries]
c = '$CC'
ar = '$AR'

[host_machine]
system = 'linux'
cpu_family = 'aarch64'
cpu = 'aarch64'
endian = 'little'

[built-in options]
c_link_args = ['--ld-path=$llvm/bin/ld.lld', '-nostdlib', '$sysroot/lib/libc.so.6']
CROSS
            cross=(--cross-file "$stage/linux.ini")
        fi
    fi
    CFLAGS="${cflags[*]}" "${meson[@]}" setup "$stage/dav1d-build" "$stage/dav1d" \
        "${cross[@]}" --buildtype=release --default-library=static -Denable_asm=true \
        -Denable_tools=false -Denable_tests=false -Dlogging=false
    ninja -C "$stage/dav1d-build" -j "$jobs" src/libdav1d.a
    upstream="$stage/dav1d-build/src/libdav1d.a"
    include="$stage/dav1d/include"
}

build_encoder() {
    local cross=()
    require "$(cmake --version | head -1 | cut -d' ' -f3)" 3.28.3
    source_tree svt-av1 https://gitlab.com/AOMediaCodec/SVT-AV1.git v4.3.0 \
        e3d63405f9ba8219913a7276c2c47d10e5d022fe "${SVT_AV1_SOURCE:-}"
    patch --quiet -d "$stage/svt-av1" -p1 < svt-once.patch
    patch --quiet -d "$stage/svt-av1" -p1 < svt-no-cli.patch
    if [[ -n $darwin_kit ]]; then
        ln -s "$llvm/bin/llvm-objcopy" "$stage/llvm-install-name-tool"
        cross=(-DCMAKE_C_COMPILER="$CC" -DCMAKE_ASM_COMPILER="$CC"
            -DCMAKE_INSTALL_NAME_TOOL="$stage/llvm-install-name-tool"
            -DENABLE_SVE=OFF -DENABLE_SVE2=OFF
            -DCMAKE_SYSTEM_NAME=Darwin -DCMAKE_SYSTEM_PROCESSOR="$darwin_arch"
            -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY)
    else
        patch --quiet -d "$stage/svt-av1" -p1 < svt-linux.patch
        if [[ -n $sysroot ]]; then
            cross=(-DCMAKE_C_COMPILER="$CC" -DCMAKE_ASM_COMPILER="$CC"
                -DCMAKE_ASM_FLAGS="${cflags[*]}"
                -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64
                -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY)
        fi
    fi
    cmake -S "$stage/svt-av1" -B "$stage/svt-build" -G Ninja "${cross[@]}" \
        -DCMAKE_C_FLAGS="${cflags[*]} -Qunused-arguments" -DCMAKE_AR="$AR" -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_SHARED_LIBS=OFF -DBUILD_TESTING=OFF -DBUILD_APPS=OFF -DEXCLUDE_HASH=ON \
        -DSVT_AV1_LTO=OFF -DENABLE_FAST_DECODE_3=ON -DLOG_QUIET=ON -DHAVE_VALGRIND_H=OFF \
        -DCOMPILE_C_ONLY=OFF
    cmake --build "$stage/svt-build" --target SvtAv1Enc -j "$jobs"
    upstream=$(find "$stage/svt-av1/Bin" -type f -name libSvtAv1Enc.a -print -quit)
    include="$stage/svt-av1/Source/API"
}

case "$member" in
    av1_decode) module=dav lib=dav1d prefix=hdav_ ;;
    av1_encode) module=svt lib=svtav1 prefix=hsvt_ ;;
    *) exit 2 ;;
esac
"$compiler" inspect . --foreign-header "hirsel.ai/$member@1/$module" "$@" > "$stage/$module.h"
case "$member" in
    av1_decode) build_decoder ;;
    av1_encode) build_encoder ;;
esac
"$CC" "${cflags[@]}" -std=c11 -O2 -fPIC -Wall -Wextra -Werror \
    -Wno-unterminated-string-initialization -I "$stage" -isystem "$include" \
    -c "hirsel_$lib.c" -o "$stage/adapter.o"
if [[ -n $darwin_kit ]]; then
    archive="libhirsel_$lib-aarch64-apple-darwin.a"
    mkdir "$stage/objects"
    "$AR" t "$upstream" | awk '{ print ++seen[$0], $0 }' > "$stage/members"
    objects=()
    while read -r occurrence name; do
        # dav1d's 8- and 16-bit objects can have the same member name.
        (cd "$stage/objects" && "$AR" xN "$occurrence" "$upstream" "$name")
        member_object="$stage/objects/${#objects[@]}-$name"
        mv "$stage/objects/$name" "$member_object"
        objects+=("$member_object")
    done < "$stage/members"
    [[ ${#objects[@]} -gt 0 ]]
    # FFI-3 requires an archive-specific prefix on definitions. Keep native
    # assembly objects and rename their cross-object references as well.
    "$llvm/bin/llvm-nm" --defined-only --extern-only --just-symbol-name "${objects[@]}" |
        LC_ALL=C sort -u |
        awk -v prefix="_$prefix" '/^_/ { print $0, prefix "internal" $0 }' > "$stage/symbols"
    for object in "$stage/adapter.o" "${objects[@]}"; do
        "$llvm/bin/llvm-objcopy" --redefine-syms="$stage/symbols" "$object"
    done
    "$darwin_kit/foreign-archive.sh" --native "$stage/$archive" "$stage/adapter.o" "${objects[@]}"
else
    archive="libhirsel_$lib$archive_suffix.a"
    "$llvm/bin/ld.lld" -r "$stage/adapter.o" "$upstream" -o "$stage/$lib.o"
    "$llvm/bin/llvm-objcopy" --wildcard --keep-global-symbol="${prefix}*" \
        --strip-unneeded "$stage/$lib.o"
    "$AR" rcsD "$stage/$archive" "$stage/$lib.o"
    "$root/ci/check-av1-archive.sh" "$stage/$archive" "$prefix"
fi
cp "$stage/$archive" "$archive"

if [[ -n ${AV1_REFERENCE_DIR:-} ]]; then
    mkdir -p "$AV1_REFERENCE_DIR"
    cp "$upstream" "$AV1_REFERENCE_DIR"
    if [[ $member == av1_decode ]]; then
        cp -r "$include/dav1d" "$AV1_REFERENCE_DIR"
    else
        cp "$include"/*.h "$AV1_REFERENCE_DIR"
    fi
fi
