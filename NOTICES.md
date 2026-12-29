# Third-party notices

The Hirsel source in this repository is covered by the [MIT license](LICENSE).
Each package carrying third-party code or native archives keeps its own notices
in its package directory:

| Package | Upstream | Notices |
| --- | --- | --- |
| `av1_decode` | VideoLAN dav1d 1.5.5 | [av1_decode/NOTICES.md](av1_decode/NOTICES.md) |
| `av1_encode` | AOMedia SVT-AV1 4.3.0 | [av1_encode/NOTICES.md](av1_encode/NOTICES.md) |
| `h264` | Cisco OpenH264 2.7.0 | [h264/NOTICES.md](h264/NOTICES.md) |
| `image_core` | Evan Wallace ThumbHash (`a652ce6e`) | [image_core/NOTICES.md](image_core/NOTICES.md) |
| `image_diff` | Dmitriy Kovalenko odiff (`1fccc46a`) | [image_diff/NOTICES.md](image_diff/NOTICES.md) |
| `image_webp` | Google libwebp 1.6.0 | [image_webp/NOTICES.md](image_webp/NOTICES.md) |
| `qr` | Project Nayuki QR Code generator (`9a217d44`) | [qr/NOTICES.md](qr/NOTICES.md) |
| `video_yuv` | Chromium libyuv (`525a3a3c`) | [video_yuv/NOTICES.md](video_yuv/NOTICES.md) |
| `image_heif` helper build | struktur AG libheif 1.23.7 and libde265 1.1.3 | [image_heif/helper/README.md](image_heif/helper/README.md) |

## Test vectors and reference fixtures

The `image_core` JPEG oracle reads libjpeg-turbo's `testimages/testorig.jpg`
and `testimages/testorig.ppm` (Independent JPEG Group, see [the notice](image_core/jpeg_vectors/README.ijg)).

The `image_core` conformance laws embed test vectors from PngSuite 2017jul19 (Willem van
Schaik, freeware; 162 valid and 14 corrupt files), the QOI official test images (`edgecase.qoi`,
`qoi_logo.qoi`, `testcard.qoi`, `testcard_rgba.qoi`; Dominic Szablewski, MIT), Go `image/gif`
conformance cases (The Go Authors, BSD-3-Clause), the image-rs/image-gif `tests` samples at
`a5f89ddc` (MIT OR Apache-2.0), and `bbb_4k.avif` and `bbb_alpha_inverted.avif` from
AOMediaCodec/av1-avif `testFiles/Microsoft` at `bf4c18d1` (Big Buck Bunny, Blender Foundation
2008 and Janus Bager Kristensen 2013, CC BY 3.0) and `fruits_2layer_thumbsize.avif` from its
`testFiles/Xiph` ("Fruits oranges, jardin japonais 2" by Léna, Wikimedia Commons, CC BY 3.0).

The codec vector scripts download these corpora at a pinned revision. This repository does not
hold them:

| Tests | Corpus | License |
| --- | --- | --- |
| `av1_encode/vectors` | VideoLAN dav1d-test-data at `61afa1ceb6029be1a8ea3f6b9c9a9672700f13bb`, with its Argon and oss-fuzz inputs | None stated in the repository |
| `h264/vectors` | `res/` streams and `test/api/decoder_test.cpp` hashes in the OpenH264 2.7.0 tarball | [BSD-2-Clause](h264/LICENSE) |
| `image_webp/vectors` | libwebp-test-data at `06ddd96e276c2c638a72d39d3c0f340afd61978c` | None stated in the repository |

Each member's `build.sh` records the upstream source pin and rebuild commands.
