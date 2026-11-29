# Video thumbnails

`thumb.index` indexes an immutable MP4 or WebM object through an exact range
reader. Use `media_container.probe.pread` for an open file. The same range
reader supplies the selected packets to `thumb.poster` and `thumb.sprite`.
Both select the latest indexed keyframe at or before the requested time.
Timestamps are milliseconds on the presentation timeline.

The decoder accepts progressive 8-bit 4:2:0 AVC and 8-bit 4:2:0 AV1.
`thumb.poster` returns RGBA8 and a ThumbHash. `thumb.sprite` returns a WebP
or AVIF sheet encoded by Image Pipeline, plus a WebVTT index. Supply the sheet URL in the layout.

Run the conformance law with an installed toolchain and ffmpeg:

```sh
video_thumb/test-vectors.sh /path/to/vectors
```

The law compares the one-second poster against an independent RGBA frame at a
40 dB RGB PSNR floor. The clips and reference frames in `vectors/posters/`
include saturated BT.709 blues. Each run loops the encoded packets into two
1 GB MP4s for the sparse-read check and remuxes the AV1 clip into WebM for
the sprite check. The output directory records these commands in
`ffmpeg-commands.txt`.

Homebrew ffmpeg 9.0.2 (formula revision 1, x264 r3222 and SVT-AV1 4.3.0)
produced the checked-in clips and frames on Darwin AArch64. To regenerate
them in a scratch directory using Bash:

```bash
set -eu
for codec in h264 av1; do
    case "$codec" in
        h264) encoder=(-c:v libx264 -preset ultrafast -crf 20 -sc_threshold 0) ;;
        av1)  encoder=(-c:v libsvtav1 -preset 8 -crf 32) ;;
    esac
    ffmpeg -hide_banner -loglevel error -y -filter_threads 2 -f lavfi \
        -i testsrc2=size=3840x2160:rate=2:duration=3 -pix_fmt yuv420p \
        -colorspace bt709 -color_trc bt709 -color_primaries bt709 -color_range tv \
        -g 2 -threads 2 "${encoder[@]}" "$codec-short.mp4"
    ffmpeg -hide_banner -loglevel error -y -filter_threads 2 -stream_loop -1 \
        -i "$codec-short.mp4" -c copy -fs 1000000000 "$codec.mp4"
    ffmpeg -hide_banner -loglevel error -y -filter_threads 2 -threads 2 \
        -i "$codec.mp4" -frames:v 1 \
        -vf 'select=eq(n\,2),scale=in_color_matrix=bt709:in_range=limited' \
        -pix_fmt rgba -f rawvideo "$codec.rgba"
    gzip -nc9 "$codec.rgba" > "$codec.rgba.gz"
done
```
