# Resizing in image_core

`image.resize(view raster, width, height, filter, light, limits)` and
`image.resize_area(view raster, area, width, height, filter, light, limits)`
resample RGBA8 rasters with separable `Box`, `Bilinear`, `Mitchell`,
`CatmullRom`, or `Lanczos3` filters.

`Light` is required on every resize entry point:

| Light | Arithmetic | Notes |
| --- | --- | --- |
| `Linear` | 16-bit premultiplied linear light via sRGB LUTs | Preserves physical brightness and color across sharp edges; recommended for photographs. |
| `Encoded` | 8-bit premultiplied encoded RGBA8 (`Q14` weights) | Faster encoded-space resampling; operates directly on encoded 8-bit values, which darkens fine high-contrast detail in photographs compared with `Linear`. |

To amortize weight tables and scratch buffers across repeated frames of the
same source rectangle, target size, filter, and light space, build a plan once
with `image.resize_plan(src_width, src_height, dst_width, dst_height, filter, light, limits)`
and apply it into a caller-owned `dst_width * dst_height * 4` byte buffer with
`image.resize_into(mut plan, view raster, area, mut dst, limits)`.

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
