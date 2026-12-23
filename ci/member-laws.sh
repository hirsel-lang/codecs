#!/bin/bash
set -euo pipefail

target=$1
args=(--all --target "$target" --rerun --test-timeout 300)
members=(image_core video_packager)
case "$target" in
    x86_64-unknown-linux-gnu)
        members+=(h264 image_pipeline)
        ;;
    aarch64-apple-darwin)
        # image_pipeline and its bench need image_webp's Contained module, unavailable on Darwin.
        # image_heif and its checks and bench need std.exec sessions from Hirsel 859c8b0967.
        members+=(h264)
        ;;
    aarch64-unknown-linux-gnu) ;;
    *) exit 2 ;;
esac
for member in "${members[@]}"; do
    grants=()
    case "$member" in
        h264)
            grants+=(--grant Foreign=hirsel.ai/h264@1/h264/H264)
            ;;
        image_pipeline)
            grants+=(
                --grant Foreign=hirsel.ai/image_webp@1/webp/Webp
                --grant Foreign=hirsel.ai/av1_decode@1/av1_decode/DecoderCodec
                --grant Foreign=hirsel.ai/av1_encode@1/av1_encode/EncoderCodec
                --grant Foreign=hirsel.ai/video_yuv@1/video_yuv/Yuv
            )
            ;;
    esac
    "$HIRSEL" test "$member" --frozen --package-store "$PACKAGE_STORE" "${args[@]}" ${grants[@]+"${grants[@]}"}
done
