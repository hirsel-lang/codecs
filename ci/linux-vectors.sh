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
AV1_REFERENCE_DIR="$reference/av1" "$work/source/av1/build.sh"
OPUS_REFERENCE_DIR="$reference/opus" "$work/source/opus/build.sh"
YUV_REFERENCE_DIR="$reference/video_yuv" "$work/source/video_yuv/build.sh"
OPENH264_REFERENCE_DIR="$reference/h264" "$work/source/h264/build.sh"
JPEG_REFERENCE_DIR="$reference/image_jpeg" "$work/source/image_jpeg/build.sh"
WEBP_REFERENCE_DIR="$reference/image_webp" "$work/source/image_webp/build.sh"

curl --proto '=https' --tlsv1.2 -fsSL \
    https://codeload.github.com/cisco/openh264/tar.gz/refs/tags/v2.7.0 -o "$reference/openh264.tar.gz"
webp_data=$(mktemp -d /tmp/ref-webp-test-data.XXXXXX)
trap 'rm -rf "$webp_data"' EXIT
git -C "$webp_data" init -q
git -C "$webp_data" fetch --depth=1 https://chromium.googlesource.com/webm/libwebp-test-data \
    06ddd96e276c2c638a72d39d3c0f340afd61978c
git -C "$webp_data" switch --detach FETCH_HEAD

av1/test-vectors.sh "$vectors/av1" "$reference/av1" "${args[@]}"
opus/test-vectors.sh "$vectors/opus" "$reference/opus" "${args[@]}"
video_yuv/test-vectors.sh "$vectors/video_yuv" "$reference/video_yuv" "${args[@]}"
h264/test-vectors.sh "$vectors/h264" "$reference/h264" "$reference/openh264.tar.gz" "${args[@]}"
image_jpeg/test-vectors.sh "$vectors/image_jpeg" "$reference/image_jpeg" "${args[@]}"
image_webp/test-vectors.sh "$vectors/image_webp" "$reference/image_webp" "$webp_data" "${args[@]}"
video_thumb/test-vectors.sh "$vectors/video_thumb" "${args[@]}"
video_transcode/test-vectors.sh "$vectors/video_transcode" law "${args[@]}"

"$HIRSEL" test "$vectors/video_yuv" --frozen --exact hirsel.ai/video_yuv@1/tests/direct_libyuv_vectors \
    --target aarch64-unknown-linux-gnu --emulator /usr/bin/qemu-aarch64 \
    --sysroot /usr/aarch64-linux-gnu --grant Foreign=hirsel.ai/video_yuv@1/video_yuv/Yuv "${args[@]}"

tar -C "$vectors" -czf "$work/darwin-fixtures.tar.gz" \
    av1/fixtures video_yuv/fixtures h264/fixtures image_jpeg/fixtures image_webp/fixtures
