#!/bin/bash
set -euo pipefail

work=$1
kit="$HIRSEL_PREFIX/libexec/hirsel/darwin-foreign"
archive=h264/libhirsel_h264-aarch64-apple-darwin.a
target=aarch64-apple-darwin
mkdir -p "$work"
git archive HEAD | tar -x -C "$work"
cd "$work"

"$HIRSEL" pack h264 --frozen -o before.hpkg
h264/build.sh --darwin "$kit" "$work/kit" --frozen
"$HIRSEL" pack h264 --frozen -o after.hpkg
cmp before.hpkg after.hpkg
sha256sum after.hpkg

inputs=$(python3 "$kit/prepare-inputs.py" "$work/kit")
"$inputs/llvm/bin/llvm-nm" --extern-only --defined-only --format=posix "$archive" > symbols
awk 'NF >= 2 {print $1}' symbols | LC_ALL=C sort > exports
diff -u - exports <<'SYMBOLS'
_hh264_copy_packet
_hh264_decode
_hh264_decoder_create
_hh264_decoder_destroy
_hh264_encode
_hh264_encoder_create
_hh264_encoder_destroy
_hh264_finish
SYMBOLS
"$HIRSEL" test h264 --all --frozen --link-only --target "$target" \
    --exact hirsel.ai/h264@1/tests/limits --grant Foreign=hirsel.ai/h264@1/h264/H264
