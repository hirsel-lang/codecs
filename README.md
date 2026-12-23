# Codecs

Hirsel libraries for video and image codecs, processing and media packaging.

| Package | Purpose |
| --- | --- |
| [hirsel.ai/av1_decode](av1_decode/) | AV1 decoding through dav1d |
| [hirsel.ai/av1_encode](av1_encode/) | AV1 encoding through SVT-AV1 |
| [hirsel.ai/video_yuv](video_yuv/) | YUV conversion and scaling |
| [hirsel.ai/h264](h264/) | H.264 encoding and decoding |
| [hirsel.ai/image_core](image_core/) | Image probing, formats, transforms, ICC conversion to sRGB, JPEG decoding and baseline encoding, and photos for display |
| [hirsel.ai/image_webp](image_webp/) | WebP encoding and decoding |
| [hirsel.ai/video_packager](video_packager/) | CMAF, HLS and DASH packaging |
| [hirsel.ai/image_pipeline](image_pipeline/) | Image negotiation, decoding and transforms |
| [hirsel.ai/video_thumb](video_thumb/) | Video posters and sprite sheets |
| [hirsel.ai/video_transcode](video_transcode/) | Video transcoding and bitrate ladders |

Use [Hirsel bootstrap-f6e2ac89](https://github.com/hirsel-lang/hirsel/releases/tag/bootstrap-f6e2ac89).
The workspace pins `media_bits@1` and `media_container@1` from the realtime repository.

## Showing photos

`image_core.photo.photo` turns a JPEG, PNG or QOI photo into sRGB pixels of the wanted size. A program
that calls it needs `image_core` alone: no native code, no `Foreign` right and no `Tasks`.
`image_pipeline.pipeline.photo` also shows WebP and AVIF, with the decoders that it is given.
A photo in another format is refused as `MissingDecoder` with the format's name.
`photo_with` takes a decoder callback for any other format, and it waits for that callback.

`Limits.max_scratch_bytes` bounds the memory that a call holds beside its input and its result. Every
buffer counts before it is reserved, and `ScratchLimit` names a budget that the call needs at least. The
decoded picture counts in `photo`, `decode` and `render`. The memory of the native codecs doesn't: dav1d,
SVT-AV1 and libyuv allocate their own, and libwebp's guest memory counts against the program's limit.

## Platforms

- **x86-64 Linux** runs the package laws and codec vectors with the pinned compiler.
- **AArch64 Linux** runs the image core, video packager and image pipeline laws and the libyuv vectors.
- **Apple Silicon macOS** runs the image core, video packager and H.264 laws,
  plus JPEG, AV1 decode and encode, YUV, H.264 and video transcode vectors.
  The compiler cannot link the Contained Wasm module in `image_webp` on macOS.
  This also rules out `image_pipeline`, `image_pipeline/bench` and `video_thumb`.

CI runs the pure rendering laws of [image_heif](image_heif/) on x86-64 Linux and macOS,
and tests the native HEIC helper on Linux. Its session checks need a launcher and run locally.
The package and its native helper remain unreleased pending patent review.

## Running the laws

```sh
hirsel fetch video_packager --locked
hirsel test video_packager --all --frozen --exact hirsel.ai/video_packager@1/tests/hls_cmaf
```

The [JPEG](image_core/jpeg_vectors/jpeg_vectors.hirsel), [WebP](image_webp/vectors/tests.hirsel) and
[AV1](av1_encode/vectors/tests.hirsel) vector laws compare every decode with the reference
library. Each package's vector script lists the reference inputs it needs.

[image_pipeline/bench](image_pipeline/bench/main.hirsel) times one stage of showing a photo, or all of
them. It reads the photo from standard input and prints the size and CRC-32 of the result; `bytes` as
a second argument prints the result itself, and `size` only the size. The stages are `probe`, `region`, `photo` and `jpeg` for
any format, and `decode`, `orient`, `crop`, `fit`, `flatten` and `encode` for a JPEG.

```sh
hirsel build image_pipeline/bench --release --frozen -o photo_stages
./photo_stages region < photo.jpg
```

The native archive digests and target triples are in the member manifests.
See [third-party notices](NOTICES.md) for the libraries linked into those archives.
