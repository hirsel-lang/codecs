# Image comparison

`hirsel.ai/image_diff@1` compares borrowed `image_core.image.Raster` values
in straight RGBA8 order. The library needs no grants. It follows
[odiff's comparison rules](https://github.com/dmtrKovalenko/odiff/tree/1fccc46a5d7672df967971b98b3aae47cb0bd67a/src)
([MIT](ODIFF-LICENSE.txt)).

```hirsel
let mut options = image_diff.defaults()
options.draw = image_diff.Mask
options.antialiasing = true
options.lines = true
let mut out = image_diff.output()
let comparison = image_diff.compare(view base, view candidate, view options, mut out)?
match comparison {
    image_diff.LayoutMismatch => false,
    image_diff.Pixels(count, _) => count == 0,
}
```

The default threshold is 0.1. A pixel counts when its squared YIQ distance
after blending over white exceeds the threshold limit. Each `IgnoreRegion`
uses inclusive zero-based corners. Antialiasing checks both images.
The default highlight is red. Set `diff_pixel` as a `0xRRGGBBAA` word.

Reuse `out` across calls. Its lists keep their capacity and the function
replaces their contents. Set `lines` or `columns` for sorted, distinct
zero-based coordinates. The library uses `column_marks` as scratch.
`out.rgba` has the base dimensions for `Copy` (the default), `Mask`
(transparent background) or `Overlay(factor)` (grayscale faded toward
white). `Nothing` leaves it empty. Both threshold and overlay factor must
be finite and in the closed interval from zero to one.

Different dimensions yield `LayoutMismatch` by default. With
`fail_on_layout_change = false`, every nontransparent pixel outside the
overlap counts, even outside the base picture. The percentage uses the
larger width times the larger height. A malformed raster, threshold or
overlay factor returns an error.

## Command

Build `image_diff/cli` from the workspace. It uses `image_core` for PNG,
JPEG and BMP and requests the native WebP interface from `image_webp`. BMP follows the
format's signed row orientation and channel masks, so legacy odiff BMP results can differ
for top-down, bitfield, or reserved-byte inputs.
It requests one helper core to decode the two inputs in parallel.
Review the compiler's access prompt when building.

```sh
hirsel build image_diff/cli --release -o image-diff
./image-diff base.png changed.png mask.png --diff-mask --aa --threshold 0.1 \
    --ignore 0:0-90:20 --output-diff-lines --parsable-stdout
```

The third path is optional. A difference writes a level-one PNG when a
path is given and exits 22. Equal pictures exit 0 without writing a file.
The command accepts different sizes unless `--fail-on-layout` is set,
in which case it exits 21. Use `--diff-color '#3366ee'`, `--diff-overlay 0.5`
or `--output-diff-cols` to change the picture or the report. The command
reads thresholds as single precision. JPEG uses the decoder in
`image_core`, so a comparison with another decoder's fast DCT can differ.
