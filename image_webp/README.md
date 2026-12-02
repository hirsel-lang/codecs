# WebP codec

`image_webp@1` uses libwebp 1.6.0 to decode stills and animations into RGBA
and to encode RGBA as lossy or lossless WebP. Callers supply the output buffers.

On Linux, the pinned Wasm module executes under FFI-15 and charges the caller
for steps and guest memory. Supply `Foreign[Webp]` through the entry's
configured grants. The guest uses SIMD128 and runs without threads. Darwin
requires compiler support for Contained modules under FFI-10.
