# WebP codec

`image_webp@1` uses libwebp 1.6.0 to decode stills and animations into RGBA
and to encode RGBA as lossy or lossless WebP. Callers supply the output buffers.

The pinned Wasm module runs on x86-64 and AArch64 Linux. The current Hirsel
compiler cannot link Contained modules on Apple Silicon macOS.
Hirsel charges the caller for steps and guest memory. Configure the
entry's `Foreign[Webp]` binding to call the SIMD128 guest, which runs without
threads or process authority.
