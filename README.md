# Codecs

Hirsel libraries for video and image codecs, processing and media packaging.

| Package | Purpose |
| --- | --- |
| [hirsel.ai/av1_decode](av1_decode/) | AV1 decoding through dav1d |
| [hirsel.ai/av1_encode](av1_encode/) | AV1 encoding through SVT-AV1 |
| [hirsel.ai/video_yuv](video_yuv/) | YUV conversion and scaling |
| [hirsel.ai/h264](h264/) | H.264 encoding and decoding |
| [hirsel.ai/image_core](image_core/) | Image probing, formats, transforms, ICC conversion to sRGB, JPEG decoding and baseline encoding, and photos for display |
| [hirsel.ai/image_diff](image_diff/) | Pixel comparison, antialiasing detection, masks and overlays |
| [hirsel.ai/image_webp](image_webp/) | WebP encoding and decoding |
| [hirsel.ai/video_packager](video_packager/) | CMAF, HLS and DASH packaging |
| [hirsel.ai/image_pipeline](image_pipeline/) | Image negotiation, decoding and transforms |
| [hirsel.ai/video_thumb](video_thumb/) | Video posters and sprite sheets |
| [hirsel.ai/video_transcode](video_transcode/) | Video transcoding and bitrate ladders |
| [hirsel.ai/qr](qr/) | QR codes from text or bytes, and back from modules or pictures |

Use [Hirsel bootstrap-06efdfa8](https://github.com/hirsel-lang/hirsel/releases/tag/bootstrap-06efdfa8).
The workspace pins `media_bits@1` and `media_container@1` from the realtime repository.

## Comparing images

[image_diff](image_diff/) compares two RGBA8 rasters without grants.
Its command reads PNG, JPEG, BMP and WebP files and can save the
differences as a PNG. See the [example and options](image_diff/README.md).

## Showing photos

`image_core.photo.photo` turns a JPEG, PNG, BMP or QOI photo into sRGB pixels of the wanted size. A program
that calls it needs `image_core` alone: no native code, no `Foreign` right and no `Tasks`.
`image_pipeline.pipeline.photo` also shows WebP and AVIF, with the decoders that it is given.
A photo in another format is refused as `MissingDecoder` with the format's name.
`photo_with` takes a decoder callback for any other format, and it waits for that callback.

`Limits.max_scratch_bytes` bounds the memory that a call holds beside its input and its result. Every
buffer counts before it is reserved, and `ScratchLimit` names a budget that the call needs at least. The
decoded picture counts in `photo`, `decode` and `render`. The memory of the native codecs doesn't: dav1d,
SVT-AV1 and libyuv allocate their own, and libwebp's guest memory counts against the program's limit.

## Making QR codes

`qr` encodes text or bytes as a QR code of version 1 to 40 (ISO/IEC 18004), in plain Hirsel. It splits
the input into digit, alphanumeric and byte segments so that the code is as small as it can be.

```hirsel
let code = qr.encode_text("https://example.org/join/314159265", qr.DEFAULTS)?
let image = qr.gray(code, 8, qr.QUIET_ZONE)
```

`DEFAULTS` takes the smallest version that fits at level M and raises the level when that costs no
version. `Options` can hold the versions, the level or the mask. Input that doesn't fit is `TooLong`.
`gray` and `rgba` draw each module as a square of whole pixels, and `dark` answers for one module.
Text is written as UTF-8 without an ECI header, as qrcodegen writes it.

## Reading QR codes

`read_modules` takes a square grid of modules, one byte each, and returns the bytes that the code holds.

```hirsel
let found = qr.read_modules(modules)?
```

It corrects as many wrong codewords as the standard allows for the version and level, and refuses a code
with more. `Reading` also has the version, level, mask, the number of corrected codewords and whether the
grid was a mirror image. ECI numbers, kanji runs, FNC1 and structured append come back beside the payload,
which is never converted to another character set. `ReadError` names the cause of a refusal.

`read_gray` takes an 8-bit gray picture and returns every code in it that can be read, each with its
`Reading` and its four corners in pixels.

```hirsel
let codes = qr.read_gray(width, height, pixels)?
let from_rgba = qr.read_gray(width, height, qr.gray_from_rgba(rgba)?)?
```

A code may be turned, slanted, on bent paper, in uneven light, light on dark or a mirror image, from about
one pixel to a module. It needs at least one light module around it unless the picture ends there. What
looks like a code but can't be read is left out, so an empty list means that none was read. A picture is
refused only when its size and its number of bytes disagree.

## Platforms

- **x86-64 Linux** runs the package laws and codec vectors with the pinned compiler.
- **AArch64 Linux** runs the image core, video packager and image pipeline laws and the libyuv vectors.
- **Apple Silicon macOS** runs the image core, image pipeline, video packager, H.264 and QR laws,
  plus JPEG, WebP, AV1 decode and encode, YUV, H.264, video thumbnail and video transcode vectors.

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
