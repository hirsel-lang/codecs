# HEIC

**Unreleased.** HEVC patent review is still open for each target platform.
Only source, build instructions and test data are available. Do not distribute
the helper or its libraries, upload build artifacts, tag or release this work
until that review is complete.

The [native helper](helper/README.md) probes a primary HEVC still image and
decodes it into upright RGBA8. It applies the HEIF item properties once.
Use only trusted test data. Process confinement is pending.

## Decode one still

`heic.decode(tasks, exec, clock, deadline_ns, input, limits)` opens the
`heic` profile in `work` with no arguments or environment. It probes the
primary image once, checks the decoder build and geometry, requests pixels
once, and closes the session. Pass an absolute monotonic deadline. The
session may spend up to five more seconds confirming a forced exit.

Check both fields of the outcome. A complete `picture` is usable even if
`finish` reports a later worker failure. An unconfirmed exit is a separate
error. No request is automatically repeated. For evidence, record
`heic.decoder()` and `heic.version()` with the picture. The helper's build
report does not authenticate the executable.

`Limits.image` bounds source bytes, pixels and image operations. The two
requests cost 70 bytes plus the file. The replies cost 88 bytes plus ICC
and 20 bytes plus four per displayed pixel. Reserve at least 38 bytes per
reply for a refusal. These totals exclude the four-byte length prefixes.
`visited_bytes` covers both requests, including rereads. A worker limit
names the allowance left for that call and what it needed.

The picture is a full-size `image_core.image.Rendered`, as returned by the
photo pipeline. The raster is opaque sRGB, with straight alpha
composited on white in linear light. The transform maps the full image and
its regions back to the clean aperture in coded pixels. The orientation in
that transform is for coordinate mapping only.

The worker accepts sRGB and Display P3 with sRGB transfer. Unspecified
primaries and transfer default to sRGB. An embedded ICC profile takes
precedence and goes through the shared image converter. Unsupported profiles
return image errors. Inconsistent frame sizes or alpha samples are
protocol errors. The lower-level `heic.render` takes the 32-byte facts and
ICC profile only, followed as a separate argument by the RGBA bytes.
It does not check a worker identity.

Run the pure rendering laws from the repository root with

```sh
hirsel test image_heif --all --exact hirsel.ai/image_heif@1/tests/primary_view \
    --exact hirsel.ai/image_heif@1/tests/opaque_reply
```

## Session tests on Linux

Build the helper and its test programs as in the helper instructions.
From the repository root, set `build` to that absolute build directory.
These tests need a compiler with `std.exec` sessions and process grants.
Use a private working directory per run. Only the test fixture writes
a PID marker there to check the worker is gone after each call.

```bash
set -euo pipefail
mkdir -p target
heic_test_profile() {
    work=$(mktemp -d "$PWD/target/heic.XXXXXX")
    chmod 0555 "$build/$1"
    printf 'exec_v1.Policy(profiles: [("heic", Profile(image: "%s", argv0: "heic", args: [[]], env: [], dirs: [("work", "%s")]))])\n' \
        "$build/$1" "$work" > "target/$2.hdata"
}
heic_test_profile session_fixture heic
heic_test_profile heic heic-primary
hirsel test image_heif/checks --all -j 4 --test-timeout 300 \
    --grant Tasks --grant Clock --grant Fs \
    --grant 'Exec=target/heic.hdata heic' --grant 'Exec=target/heic-primary.hdata heic'
```

## Whole-image measurements

Use the same private working directory and worker policy as for the tests.
Build the helper in Release mode. From the repository root run

```bash
hirsel build image_heif/bench --release --json -o target/reader > target/reader.json
target/reader '--hirsel-exec=target/heic-primary.hdata heic' rgba < still.heic > pixels.rgba
target/reader '--hirsel-exec=target/heic-primary.hdata heic' jpeg < still.heic > fitted.jpg
```

The first command that reads the still writes every displayed RGBA byte.
The second fits the original to 1568 by 1568 and writes a quality 85 JPEG.
Since `image_pipeline.photo` takes encoded bytes, both the JPEG workload and
its reference include a lossless QOI encode and decode. The `reference` mode
reads independently decoded opaque RGBA8 at 4000 by 3000 or 8000 by 6000
and runs only that same fit and encode path. It checks the handoff between
the two stages. Check the JPEG separately with another reader.
