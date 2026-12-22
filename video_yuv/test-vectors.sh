#!/bin/sh
# Usage: test-vectors.sh WORK_DIR REFERENCE_DIR [hirsel test options]
# REFERENCE_DIR is the YUV_REFERENCE_DIR output of build.sh for this host.
set -eu
codec=$(cd "$(dirname "$0")" && pwd)
compiler=${HIRSEL:-hirsel}
llvm=${LLVM_PREFIX:?set LLVM_PREFIX to the pinned LLVM tree}
mkdir -p "$1/fixtures"
work=$(cd "$1" && pwd)
reference=$(cd "$2" && pwd)
shift 2
cp "$codec"/*.hirsel "$codec"/*.a "$codec/vectors/tests.hirsel" "$work"
(cd "$codec" && "$compiler" config vector-package hirsel.hdata vectors/test.hdata "$work/fixtures") > "$work/hirsel.hdata"
"$llvm/bin/clang" -O2 -std=c11 -Wall -Wextra -Werror -I "$reference/include" \
    "$codec/vectors/reference.c" "$reference/libyuv.a" -o "$work/reference"
(cd "$work/fixtures" && ../reference)
cd "$work"
"$compiler" lock .
"$compiler" test . --frozen --exact hirsel.ai/video_yuv@1/tests/direct_libyuv_vectors \
    --grant Fs --grant Foreign=hirsel.ai/video_yuv@1/video_yuv/Yuv "$@"
