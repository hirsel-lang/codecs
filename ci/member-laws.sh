#!/bin/bash
set -euo pipefail

target=$1
args=(--target "$target" --rerun --test-timeout 300)
members=(image_core video_packager)
case "$target" in
    x86_64-unknown-linux-gnu|aarch64-apple-darwin)
        members+=(h264 image_pipeline)
        ;;
    aarch64-unknown-linux-gnu)
        args+=(--emulator "$QEMU_AARCH64" --sysroot /usr/aarch64-linux-gnu)
        ;;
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
                --grant Foreign=hirsel.ai/image_jpeg@1/image_jpeg/Jpeg
                --grant Foreign=hirsel.ai/image_webp@1/webp/Webp
                --grant Foreign=hirsel.ai/av1_decode@1/av1_decode/DecoderCodec
                --grant Foreign=hirsel.ai/av1_encode@1/av1_encode/EncoderCodec
                --grant Foreign=hirsel.ai/video_yuv@1/video_yuv/Yuv
            )
            ;;
    esac
    "$HIRSEL" fetch "$member" --locked
    if ((${#grants[@]})); then
        "$HIRSEL" test "$member" --frozen "${args[@]}" "${grants[@]}"
    else
        "$HIRSEL" test "$member" --frozen "${args[@]}"
    fi
done
