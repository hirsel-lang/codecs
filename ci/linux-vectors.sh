#!/bin/bash
set -euo pipefail

work=$1
kit="$HIRSEL_PREFIX/libexec/hirsel/darwin-foreign"
mkdir -p "$work"/{source,reference,vectors}
git archive HEAD | tar -x -C "$work/source"
inputs=$(python3 "$kit/prepare-inputs.py" "$work/kit")
export LLVM_PREFIX="$inputs/llvm"

reference="$work/reference"
vectors="$work/vectors"
args=(--all --rerun --test-timeout 300)
AV1_REFERENCE_DIR="$reference/av1" "$work/source/av1_decode/build.sh"
AV1_REFERENCE_DIR="$reference/av1" "$work/source/av1_encode/build.sh"
YUV_REFERENCE_DIR="$reference/video_yuv" "$work/source/video_yuv/build.sh"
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

aarch64_yuv() (
    cd "$vectors/video_yuv" && "$HIRSEL" test . --frozen --exact hirsel.ai/video_yuv@1/tests/direct_libyuv_vectors \
        --target aarch64-unknown-linux-gnu --grant Fs --grant Foreign=hirsel.ai/video_yuv@1/video_yuv/Yuv "${args[@]}"
)

failed=()
suite() {
    local name=$1
    shift
    "$@" || failed+=("$name")
}
suite AV1 av1_encode/test-vectors.sh "$vectors/av1_encode" "$reference/av1" "${args[@]}"
suite libyuv video_yuv/test-vectors.sh "$vectors/video_yuv" "$reference/video_yuv" "${args[@]}"
suite H.264 h264/test-vectors.sh "$vectors/h264" "$reference/h264" "$reference/openh264.tar.gz" "${args[@]}"
suite JPEG image_core/jpeg_vectors/test-vectors.sh "$vectors/image_core" "$reference/jpeg" "${args[@]}"
suite WebP image_webp/test-vectors.sh "$vectors/image_webp" "$reference/image_webp" "$webp_data" "${args[@]}"
suite thumbnail video_thumb/test-vectors.sh "$vectors/video_thumb" "${args[@]}"
suite transcode video_transcode/test-vectors.sh "$vectors/video_transcode" law "${args[@]}"
suite "AArch64 libyuv" aarch64_yuv

if (( ${#failed[@]} )); then
    printf 'failed codec suite: %s\n' "${failed[@]}" >&2
    exit 1
fi

tar -C "$vectors" -czf "$work/darwin-fixtures.tar.gz" \
    av1_encode/fixtures video_yuv/fixtures h264/fixtures image_core/fixtures image_webp/fixtures
