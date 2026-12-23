# HEIC

**Unreleased.** HEVC patent review is still open for each target platform.
Only source, build instructions and test data are available. Do not distribute
the helper or its libraries, upload build artifacts, tag or release this work
until that review is complete.

The [native helper](helper/README.md) probes a primary HEVC still image and
decodes it into upright RGBA8. It applies the HEIF item properties once.
There is no session client or process confinement yet. Use only trusted test
data.

Pass the successful probe and decode payloads, with both reply headers
removed, to `heic.render(facts, take rgba, limits)`. It returns
`image_core.image.Rendered`. The raster is opaque sRGB, with straight alpha
composited on white in linear light. The transform maps the full image and
its regions back to the clean aperture in coded pixels. The orientation in
that transform is for coordinate mapping only.

The worker accepts sRGB and Display P3 with sRGB transfer. Unspecified
primaries and transfer default to sRGB. An embedded ICC profile takes
precedence and goes through the shared image converter. Unsupported profiles
and malformed pixels return image errors.

Run the pure rendering law from the repository root with

```sh
hirsel test image_heif --all --exact hirsel.ai/image_heif@1/tests/primary_view
```
