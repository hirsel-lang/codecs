# Third-party notices

The Hirsel source in this repository is covered by the [MIT license](LICENSE).
The native archives and reference tests use the following upstream code.

| Package | Upstream | License and notices |
| --- | --- | --- |
| `av1_decode` | VideoLAN dav1d 1.5.5 | [License and notices](av1_decode/LICENSE.md) |
| `av1_encode` | AOMedia SVT-AV1 4.3.0 | [License and notices](av1_encode/LICENSE.md) |
| `video_yuv` filter math and test oracle | libyuv at `525a3a3c726caf41c1e407c040b698cbb45e188c` | [License](video_yuv/LICENSE), [patents](video_yuv/PATENTS), [authors](video_yuv/AUTHORS) |
| `h264` | Cisco OpenH264 2.7.0 | [License](h264/LICENSE) |
| `image_core` JPEG test oracle | libjpeg-turbo 3.2.1 | [License](image_core/jpeg_vectors/LICENSE.libjpeg-turbo.md), [Independent JPEG Group notice](image_core/jpeg_vectors/README.ijg) |
| `image_webp` | Google libwebp 1.6.0 | [License](image_webp/COPYING.libwebp), [patents](image_webp/PATENTS.libwebp) |

The `image_core` JPEG oracle reads libjpeg-turbo's `testimages/testorig.jpg`
and `testimages/testorig.ppm` (Independent JPEG Group, see [the notice](image_core/jpeg_vectors/README.ijg)).

The `image_core` conformance laws embed test vectors from PngSuite (Willem van Schaik,
freeware), the QOI official test images (`edgecase.qoi`, `qoi_logo.qoi`, `testcard.qoi`,
`testcard_rgba.qoi`; Dominic Szablewski, MIT), and Go `image/gif` conformance cases
(The Go Authors, BSD-3-Clause).

Build scripts record upstream source pins and rebuild commands.
