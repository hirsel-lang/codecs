# HEIC primary image decoder

This directory contains the native part of a separate helper. Only the test
executable opens files. The decoder takes borrowed bytes, asks libheif for the
primary item, requires a direct HEVC image (`hvc1`) and selects `libde265`.
It keeps the source colour profile and native planes after container transforms.
The decoder rejects sequence and AVIF brands, unsupported primary types
(including grids), and luma depths other than 8 and 10. Only 8-bit 4:2:0
samples have been checked here.

## Build and check

Run from the repository root on Linux with CMake 3.24 or newer, Make, a C
compiler and a C++20 compiler. The first build downloads two source archives.

```sh
build=$(mktemp -d)
cmake -S image_heif/helper -B "$build"
cmake --build "$build" -j 4
ctest --test-dir "$build" --no-tests=error --output-on-failure -R '^primary_samples$'
```

[The build](CMakeLists.txt) verifies both SHA-256 digests before extraction.
It builds unmodified Release shared libraries. The libde265 adapter is
compiled into libheif. Plugin loading and parallel tile decoding are off.
`ENABLE_DECODER=OFF` disables the standalone dec265 tool. The library still
decodes HEVC. The test binary loads both libraries from `$ORIGIN/native/lib`
and libheif resolves libde265 beside itself. Check resolved paths with
`ldd "$build/check_primary"`. No library binary is stored in this repository.

The test compares each active sample in Y, Cb, Cr order, then alpha when
present. It checks dimensions, excludes stride padding and rejects missing
or trailing reference bytes. It also checks truncation, incomplete 32-bit
and extended-length boxes, AVIF and sequence branding.

The two files under `tests/ramp.*` are original synthetic test data under
the [repository licence](../../LICENSE). For each point in a 64 by 64 square
the RGB values were `4*x`, `4*y`, `4*(x XOR y)`. Pillow-heif 1.9.0 encoded
the image with x265 4.3+1-e9b8812, quality 85, 4:2:0, no thread pool and one
frame thread. FFmpeg's native HEVC decoder (libavcodec 63.24.100,
libavformat 63.16.100 via PyAV 19.1.0) produced the full-range reference.
Neither encoder nor reference decoder is linked into the helper.
To reproduce the planes with a matching FFmpeg build, run

```sh
ffmpeg -v error -c:v hevc -i image_heif/helper/tests/ramp.heic -frames:v 1 \
  -pix_fmt yuvj420p -f rawvideo - | cmp - image_heif/helper/tests/ramp.yuv
```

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
