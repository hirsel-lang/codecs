# JPEG encoding in image_core

`image.encode_jpeg(mut out, view raster, area, quality, limits)` writes a
baseline JFIF image of the selected rectangle. It reads RGBA in place,
ignores alpha and appends to `out` only on success. Quality ranges from
1 to 100. The pixel and byte budgets apply to the rectangle and the
appended file respectively.

`image.encode_jpeg_with(mut out, view raster, area, quality, encoding, limits)`
selects a `JpegEncoding`. All choices use the standard Huffman tables and
IJG quality scaling.

| Encoding | Components | Rounding |
| --- | --- | --- |
| `Fractional420` | 4:2:0 | The default used by `encode_jpeg`. Keeps two fractional bits in color conversion and uses the AAN transform. |
| `Integer420` | 4:2:0 | Round to 8-bit components before averaging chroma in 2 × 2 groups. |
| `Integer444` | 4:4:4 | Keep each pixel’s chroma, useful for sharp colored edges. |
| `IntegerGray` | Luma only | Compute luma from the RGB channels. |

The integer modes use the accurate integer forward DCT and libjpeg's
rounding, edge padding and table layout. Use them for reproducible output
with the same settings as libjpeg-turbo's `JDCT_ISLOW` and fixed tables.
