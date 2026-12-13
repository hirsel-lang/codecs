#!/bin/bash
set -euo pipefail

work=$1
kit="$HIRSEL_PREFIX/libexec/hirsel/darwin-foreign"
mkdir -p "$work"/{source,reference,vectors}
git archive HEAD | tar -x -C "$work/source"
inputs=$(python3 "$kit/prepare-inputs.py" "$work/kit")
export LLVM_SYS_231_PREFIX="$inputs/llvm"

reference="$work/reference"
vectors="$work/vectors"
args=(--rerun --test-timeout 300)
AV1_REFERENCE_DIR="$reference/av1" "$work/source/av1_decode/build.sh"
AV1_REFERENCE_DIR="$reference/av1" "$work/source/av1_encode/build.sh"
"$work/source/video_yuv/vectors/build-reference.sh" "$reference/video_yuv"
OPENH264_REFERENCE_DIR="$reference/h264" "$work/source/h264/build.sh"
"$work/source/image_core/jpeg_vectors/build-reference.sh" "$reference/jpeg"
"$work/source/image_webp/vectors/build-reference.sh" "$reference/image_webp"

curl --proto '=https' --tlsv1.2 -fsSL \
    https://codeload.github.com/cisco/openh264/tar.gz/refs/tags/v2.7.0 -o "$reference/openh264.tar.gz"
webp_data=$(mktemp -d /tmp/ref-webp-test-data.XXXXXX)
trap 'rm -rf "$webp_data"' EXIT
git -C "$webp_data" init -q
git -C "$webp_data" fetch --depth=1 https://chromium.googlesource.com/webm/libwebp-test-data \
    06ddd96e276c2c638a72d39d3c0f340afd61978c
git -C "$webp_data" switch --detach FETCH_HEAD

av1_encode/test-vectors.sh "$vectors/av1_encode" "$reference/av1" "${args[@]}"
video_yuv/test-vectors.sh "$vectors/video_yuv" "$reference/video_yuv" "${args[@]}"
h264/test-vectors.sh "$vectors/h264" "$reference/h264" "$reference/openh264.tar.gz" "${args[@]}"
image_core/jpeg_vectors/test-vectors.sh "$vectors/image_core" "$reference/jpeg" "${args[@]}"
image_webp/test-vectors.sh "$vectors/image_webp" "$reference/image_webp" "$webp_data" "${args[@]}"
video_thumb/test-vectors.sh "$vectors/video_thumb" "${args[@]}"
video_transcode/test-vectors.sh "$vectors/video_transcode" law "${args[@]}"

"$HIRSEL" test "$vectors/video_yuv" --frozen --exact hirsel.ai/video_yuv@1/tests/direct_libyuv_vectors \
    --exact hirsel.ai/video_yuv@1/tests/rotation_preserves_padding \
    --exact hirsel.ai/video_yuv@1/tests/box_scale_uses_exact_average_for_wide_sums \
    --target aarch64-unknown-linux-gnu --emulator "$QEMU_AARCH64" \
    --sysroot /usr/aarch64-linux-gnu "${args[@]}"

tar -C "$vectors" -czf "$work/darwin-fixtures.tar.gz" \
    av1_encode/fixtures video_yuv/fixtures h264/fixtures image_core/fixtures image_webp/fixtures
