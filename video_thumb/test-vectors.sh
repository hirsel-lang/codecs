#!/bin/sh
# Usage: test-vectors.sh WORK_DIR [hirsel test options]
set -eu
package=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
work=$1
shift
compiler=${HIRSEL:-hirsel}
HIRSEL="$compiler" python3 "$package/vectors/prepare.py" "$work"
cd "$work"
"$compiler" lock video_thumb
"$compiler" test video_thumb --frozen --release \
    --exact hirsel.ai/video_thumb@1/tests/sparse_posters_and_sprite_cues \
    --grant Fs --grant Clock --grant Stdout \
    --grant Foreign=hirsel.ai/image_webp@1/webp/Webp \
    --grant Foreign=hirsel.ai/h264@1/h264/H264 \
    --grant Foreign=hirsel.ai/av1_decode@1/av1_decode/DecoderCodec \
    --grant Foreign=hirsel.ai/av1_encode@1/av1_encode/EncoderCodec \
    --grant Foreign=hirsel.ai/video_yuv@1/video_yuv/Yuv \
    "$@"
