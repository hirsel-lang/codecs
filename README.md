# Codecs

Hirsel libraries for video and image codecs, processing and media packaging.

| Package | Purpose |
| --- | --- |
| [hirsel.ai/av1_decode](av1_decode/) | AV1 decoding through dav1d |
| [hirsel.ai/av1_encode](av1_encode/) | AV1 encoding through SVT-AV1 |
| [hirsel.ai/video_yuv](video_yuv/) | YUV conversion and scaling |
| [hirsel.ai/h264](h264/) | H.264 encoding and decoding |
| [hirsel.ai/image_core](image_core/) | Image probing, formats, transforms, ICC conversion to sRGB, and JPEG decoding and baseline encoding |
| [hirsel.ai/image_webp](image_webp/) | WebP encoding and decoding |
| [hirsel.ai/video_packager](video_packager/) | CMAF, HLS and DASH packaging |
| [hirsel.ai/image_pipeline](image_pipeline/) | Image negotiation, decoding and transforms |
| [hirsel.ai/video_thumb](video_thumb/) | Video posters and sprite sheets |
| [hirsel.ai/video_transcode](video_transcode/) | Video transcoding and bitrate ladders |

Use [Hirsel bootstrap-d273a171](https://github.com/hirsel-lang/hirsel/releases/tag/bootstrap-d273a171).
The workspace pins `media_bits@1` and `media_container@1` from the realtime repository.

```sh
hirsel fetch video_packager --locked
hirsel test video_packager --all --frozen --exact hirsel.ai/video_packager@1/tests/hls_cmaf
```

The [JPEG](image_core/jpeg_vectors/jpeg_vectors.hirsel), [WebP](image_webp/vectors/tests.hirsel) and
[AV1](av1_encode/vectors/tests.hirsel) vector laws compare every decode with the reference
library. Each package's vector script lists the reference inputs it needs.

The native archive digests and target triples are in the member manifests.
See [third-party notices](NOTICES.md) for the libraries linked into those archives.
