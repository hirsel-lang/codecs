# HEIC primary image decoder

Only the tests open image files. The worker takes borrowed bytes, asks
libheif for the top-level primary image and selects libde265. The primary
can be a direct HEVC item or a grid of HEVC tiles. The worker applies
container transforms in property order. It ignores EXIF orientation and
never falls back to a thumbnail. Use only trusted test data.
See the [host instructions](../README.md) for the experimental launcher.

## Build and check

Run from the repository root on Linux or macOS with CMake 3.24 or newer, Make, a C
compiler and a C++20 compiler. The first build downloads two source archives.

```sh
build=$(mktemp -d)
cmake -S image_heif/helper -B "$build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$build" -j 4
ctest --test-dir "$build" --no-tests=error --output-on-failure
```

[The build](CMakeLists.txt) verifies both SHA-256 digests before extraction.
It builds unmodified Release shared libraries. The libde265 adapter is
compiled into libheif. Plugin loading and parallel tile decoding are off.
`ENABLE_DECODER=OFF` disables the standalone dec265 tool. The library still
decodes HEVC. On Linux the worker loads both libraries from `$ORIGIN/native/lib`
and libheif resolves libde265 beside itself. Check resolved paths with
`ldd "$build/heic"`. On macOS, check the `@rpath` names with
`otool -L "$build/heic"`. The search path is `@loader_path/native/lib`.
No library binary is stored in this repository.

The test compares each active sample in Y, Cb, Cr order, then alpha when
present. It checks dimensions, excludes stride padding and rejects missing
or trailing reference bytes. It also checks truncation, incomplete 32-bit
and extended-length boxes, AVIF and sequence branding.

All images and reference pixels under `tests/` are original synthetic data under
the [repository licence](../../LICENSE). For each point in a 64 by 64 square
the `ramp` RGB values were `4*x`, `4*y`, `4*(x XOR y)`. Pillow-heif 1.9.0 encoded
the image with x265 4.3+1-e9b8812, quality 85, 4:2:0, no thread pool and one
frame thread. FFmpeg's native HEVC decoder (libavcodec 63.24.100,
libavformat 63.16.100 via PyAV 19.1.0) produced the full-range reference.
Neither encoder nor reference decoder is linked into the helper.
To reproduce the planes with a matching FFmpeg build, run

```sh
ffmpeg -v error -c:v hevc -i image_heif/helper/tests/ramp.heic -frames:v 1 \
  -pix_fmt yuvj420p -f rawvideo - | cmp - image_heif/helper/tests/ramp.yuv
```

The other samples use quality 84. At each pixel the channels are
`3*x`, `4*y`, `2*(x XOR y)`, and for alpha `4*x`, all modulo 256.
The grid has four 64-pixel square tiles. The 160 by 96 image has a
64-pixel thumbnail. The 10-bit Display P3 and 12-bit depth cases use
16-bit encoder input with each byte multiplied by 257. The turned image
uses the ramp bitstream cropped to [8,40) by [12,60), rotated 90 degrees
counterclockwise and mirrored horizontally.

For the JPEG comparison, Pillow 10.2.0 with libjpeg-turbo 2.1.5 reads
`turned.rgba` as 48 by 32 RGBA pixels, converts to RGB, applies
`Image.Transpose.TRANSVERSE` and saves with EXIF orientation 7, quality
100 and no chroma subsampling. This keeps the same scene and orientation
while avoiding chroma averaging across the crop edges.

For the RGBA references, decode each HEVC stream independently with FFmpeg.
Upsample chroma by nearest neighbour, apply full-range BT.601, scale by
255 divided by the maximum sample value and round to the nearest byte.
Assemble tiles in row order and apply the above crop and transforms in
array coordinates. RGB may differ by one level from integer conversion.
Alpha must match exactly. These comparisons precede the Hirsel colour and
compositing step.

For a Linux ARM64 cross build on Debian or Ubuntu, use the same build and
test commands with this configure command and a fresh build directory.

```sh
cmake -S image_heif/helper -B "$build" -DCMAKE_SYSTEM_NAME=Linux \
  -DCMAKE_SYSTEM_PROCESSOR=aarch64 -DCMAKE_C_COMPILER=aarch64-linux-gnu-gcc \
  -DCMAKE_CXX_COMPILER=aarch64-linux-gnu-g++ \
  '-DCMAKE_CROSSCOMPILING_EMULATOR=qemu-aarch64;-L;/usr/aarch64-linux-gnu'
```

## Pipe protocol v1

Run `"$build/heic"` with no arguments. Use one process per image and wait
for each complete reply before writing again. Close stdin to finish. A
successful session requires EOF between frames, all expected replies with
matching headers, and exit status zero. A refusal is the last reply. A
malformed request ends the session with exit status 2 and no reply to that
request. Treat any abnormal exit or incomplete exchange as a failed session.

Each frame starts with the payload length (u32, excluding these four bytes).
All integers are unsigned big-endian with no padding. Start every session
with the following exchange. The four-byte lengths are included here.

```text
hello  0000000b 01 00 00 0000000000000000
yes    00000015 01 00 00 0000000000000000 00 0000000000000000 01
no     00000015 01 00 00 0000000000000000 00 0000000000000000 00
```

The worker replies yes only when its soft and hard core dump limits are both
one byte, as both launcher modes leave them. Hello
carries no image, options or limits and visits zero bytes. Wait for the
whole answer before probe. A second hello is invalid. The worker reserves
exits 120 through 122 for the launcher.

Each subsequent request starts
with version (u8, 1), codec (u8, 2), operation (u8) and ID (u64, starting
at 1 and increasing by one without wrap). Three u64 values follow in order.
They limit source bytes visited, image pixels and reply payload bytes
for this call. Reserve at least 38 reply bytes for a limit refusal.
The caller tracks cumulative budgets across calls.

| Operation | After the 35 request bytes | Success after the 20 reply bytes |
| --- | --- | --- |
| 1 Probe, once at ID 1 | Entire image, 1 byte to 64 MiB | Image facts |
| 2 Decode, repeatable | Empty | Packed straight RGBA8, top row first |

Replies echo the first 11 request bytes, then status (u8) and visited
bytes (u64). Visits include top-level box and brand reads and every
successful source read by libheif, including rereads. Transport bytes and
seeks are separate. A blocked read spends no bytes.

On success (0), the probe retains the source and handle. It returns
32 bytes of facts followed by any ICC profile, then the length (u8) and
UTF-8 bytes of the decoder build, `1.0.0/libheif-1.23.7/libde265-1.1.3`.
The worker checks both loaded library versions at startup. The host checks
the build before requesting pixels. A probe without a profile now takes
88 bytes including the reply header and excluding the length prefix.

| Offset | Type | Field |
| --- | --- | --- |
| 0 | 2 × u32 | Displayed width and height |
| 8 | u8 | Luma depth, 8 or 10 |
| 9 | u8 | Source alpha present, 0 or 1 |
| 10 | u8 | Orientation in EXIF numbering, 1 through 8 |
| 11 | 4 × u32 | Left, top, right and bottom of the half-open aperture in coded pixels |
| 27 | u8 | 0 sRGB, 1 Display P3, 2 embedded ICC |
| 28 | u32 | ICC byte count, positive only for colour 2 |

The worker checks the size of the full reply before copying a profile or
decoding pixels. The pixel budget covers both the coded canvas and the
displayed image. The smaller of the caller limit and 64 million pixels
also bounds native image allocations during decode. A 10-bit image is
converted to RGB at full precision before rounding to 8 bits in fixed
size chunks. Alpha stays straight until the Hirsel caller composites it.

On final refusal (1), the next byte names damage (1), unsupported item or
plane layout (3), a limit (6), AVIF (128), sequence (129), unsupported
depth (130), missing decoder (131), native security limit (132), unsupported
colour (133) or premultiplied alpha (134).
Only limit 6 adds a kind (u8), allowed value (u64) and requested value
(u64). Kinds are visited bytes (3), pixels (5) and reply bytes (6).
On transient failure (2), one byte names allocation (1) or internal
failure (2).

The `worker_frames` test starts the executable with pipes, sends recorded
requests, checks headers and the FFmpeg pixel references, and checks EOF, invalid frames and refusal bodies.

## Distribution review

| Library | Source and terms | SHA-256 of release archive |
| --- | --- | --- |
| libheif 1.23.7 | [Source](https://github.com/strukturag/libheif/releases/download/v1.23.7/libheif-1.23.7.tar.gz) · [COPYING](https://github.com/strukturag/libheif/blob/v1.23.7/COPYING) | `f7483e818503ea6224c8863e4a56ac02c7089021a98472c811c12aa19faf2475` |
| libde265 1.1.3 | [Source](https://github.com/strukturag/libde265/releases/download/v1.1.3/libde265-1.1.3.tar.gz) · [COPYING](https://github.com/strukturag/libde265/blob/v1.1.3/COPYING) | `554228bd17788c99a7e63b37ab5634722190e6e2bf60c1dcb01cef328e133905` |

Both libraries use LGPL-3.0-or-later. Before distributing a build, retain
copyright and component notices, supply LGPLv3 and GPLv3 texts and provide
corresponding library source including build instructions and any changes.
Preserve replacement with compatible modified libraries and reverse
engineering for debugging those changes. Check whether installation
information is required for the target device. Review all runtime dependencies
in the actual distribution.

Neither Linux x86-64 nor Linux arm64 has patent clearance. For each target
record the exact decoder build, supported HEVC profiles and bit depths,
countries of use and distribution, hosted versus distributed use,
device and service volumes, and any existing hardware or software licences.
Check coverage of software still-image decoding, redistribution, applicable
patent pools and independent rights holders before shipping. Dynamic linking
alone establishes no patent coverage.
