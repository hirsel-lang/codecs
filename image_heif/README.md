# HEIC

**Unreleased.** HEVC patent review is still open for each target platform.
Only source, build instructions and test data are available. Do not distribute
the helper or its libraries, upload build artifacts, tag or release this work
until that review is complete.

The [native helper](helper/README.md) probes a primary HEVC still image and
decodes it into upright RGBA8. It applies the HEIF item properties once.
Use only trusted test data during qualification. On x86-64 Linux, both
`Run` on the host and `Verify` inside a restricted container passed the
six laws. The 12 and 48 megapixel stills matched the reference RGBA bytes
in both modes. Missing isolation and a mismatched helper were refused.
Cancellation and deadline expiry left no helper running.

On ARM64 Linux, under full machine emulation, the helper tests passed, and
so did the six laws in both modes. The 12 megapixel still matched the reference RGBA
bytes, and its JPEG matched the x86-64 one. Under emulation the 48 megapixel
still needs more than the 30 second CPU limit. No ARM64 hardware was used.

Refuse untrusted images on macOS and Linux before 6.2. There is no macOS
launcher. Host isolation needs Linux 6.2 or later with Landlock ABI 3 or
newer. Never fall back to direct execution when isolation is unavailable.

## Decode one still

`heic.decode(tasks, exec, clock, deadline_ns, input, limits, config)` opens the
`heic` profile in `work` with an empty environment. Use the Linux
`hirsel-confine` launcher as the profile image. Pin every argument as a
literal. `heic.launcher(Run, helper, sha256, read)` takes the absolute
worker path, its 32 digest bytes and the ordered absolute paths the dynamic
loader needs. Protect the launcher, libraries and policy against changes.
Only the worker digest is checked by the launcher.

The defaults are 1,073,741,824 bytes of address space, 30 CPU seconds and
16 file descriptors. A 48 MP opaque test image on x86-64 Linux needed
386,896 KiB of peak virtual memory and 4.9 CPU seconds. Startup used
descriptors through 5, with only 0–2 open at output. These defaults leave
room for larger images and library variation. Adjust the fields of
`Launcher` and the matching literals together. The absolute monotonic
deadline covers startup, all three requests and shutdown. The session may
spend up to five more seconds confirming a forced exit.

Before sending any input the host asks whether the worker runs with the
launcher's one-byte core limit. A negative reply gives `NotConfined`. A malformed
answer fails the exchange. Before the first answer, exits 120, 121 and
122 give `LauncherArguments`, `IsolationUnavailable` and `HelperStart`.
Later exits belong to the worker. The answer detects a misconfigured launch.
It does not prove isolation: anyone who starts the worker can set that limit.

`Run` applies isolation. `Verify` checks isolation supplied by the operator.
An ordinary container with accessible devices or procfs fails these checks.
The tested operator starts the launcher as PID 1 in a new session under
bubblewrap, with all capabilities dropped, the launcher call filter, a
one-byte core limit and a read-only root. It binds only the launcher,
helper, interpreter, loader cache and individual libraries. Include the
readable launcher in the read list. Bind libraries without execute bits.
Without procfs, glibc may fail to resolve `$ORIGIN`. Bind libheif and
libde265 at their standard loader paths inside the container and use
those same paths in the profile.

Only `heic.decode_trusted_unconfined(tasks, exec, clock, deadline_ns, input, limits)`
starts the worker directly with no arguments and accepts a valid negative
answer. Neither entry point retries or changes mode. After hello, the host
probes the primary image, checks the decoder build and geometry, requests
pixels once and closes the session.

Check both fields of the outcome. A complete `picture` is usable even if
`finish` reports a later worker failure. An unconfirmed exit is a separate
error. No request is automatically repeated. For evidence, record
`heic.decoder()` and `heic.version()` with the picture. The helper's build
report does not authenticate the executable.

`Limits.image` bounds source bytes, pixels and image operations. The three
frames cost 81 request bytes plus the file. Replies cost 21 bytes for
hello, 88 bytes plus ICC for probe and 20 bytes plus four per displayed
pixel for decode. Reserve at least 38 bytes each for probe and decode.
These totals exclude the four-byte length prefixes.
`visited_bytes` covers probe and decode, including rereads. A worker limit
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
From the repository root, set `build` to that absolute build directory and
`launcher` to the absolute path of a checksum-verified, read-only
`hirsel-confine`. Set `mode=run` for the host. For `mode=verify`, set
`launcher` to the operator program that accepts the same literal arguments
and starts `/hirsel-confine` inside the container. The example uses glibc,
GCC, a Debian-style library layout and a compiler with `std.exec` sessions
and process grants. Use simple paths without quotes,
backslashes or whitespace. Run `ldd` only on your own trusted builds.
The generated profiles separate the real worker, the launcher refusal
cases and a direct test peer. Only the direct peer uses a PID marker.

```bash
set -euo pipefail
mkdir -p target/heic-data
case "$mode" in run|verify) ;; *) exit 1 ;; esac
printf %s "$mode" > target/heic-data/mode
printf %s "$(uname -m)" > target/heic-data/arch
work=$(mktemp -d "$PWD/target/heic.XXXXXX")
cp image_heif/helper/tests/turned.{heic,rgba,jpg} target/heic-data/
for name in heic session_fixture; do
    chmod 0555 "$build/$name"
    printf %s "$build/$name" > "target/heic-data/$name.path"
    printf %s "$(sha256sum "$build/$name" | cut -d' ' -f1)" > "target/heic-data/$name.sha256"
    ldd "$build/$name" | awk '$2 == "=>" && $3 ~ /^\// {print $3}' > "target/heic-data/$name.libs"
    echo /etc/ld.so.cache >> "target/heic-data/$name.libs"
    if [[ $mode == verify ]]; then
        sed -i "s|^${build}/native/lib/|/lib/$(gcc -print-multiarch)/|" "target/heic-data/$name.libs"
        echo /hirsel-confine >> "target/heic-data/$name.libs"
    fi
done
heic_args() {
    local path
    printf '[Lit("%s"), Lit("--memory=1073741824"), Lit("--cpu=%s"), Lit("--files=16"), ' "$mode" "$2"
    while read -r path; do printf 'Lit("--read=%s"), ' "$path"; done < "$3"
    printf 'Lit("--sha256=%s"), Lit("--"), Lit("%s")]' "$(< "target/heic-data/$4.sha256")" "$build/$1"
}
heic_policy() {
    printf 'exec_v1.Policy(profiles: [("heic", Profile(image: "%s", argv0: "heic", args: [%s], env: [], dirs: [("work", "%s")]))])\n' \
        "$1" "$2" "$work" > "target/$3.hdata"
}
peer='[]'
for name in no missing version id status visits flag extra short silent late; do
    peer+=', [Lit("run"), Lit("--memory=1073741824"), Lit("--cpu=30"), Lit("--files=16"), '
    peer+='Lit("--sha256=000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"), '
    peer+="Lit(\"--\"), Lit(\"/$name\")]"
done
heic_policy "$build/session_fixture" "$peer" heic
heic_policy "$launcher" "$(heic_args heic 30 target/heic-data/heic.libs heic)" heic-primary
libs=target/heic-data/session_fixture.libs
fixture_args=$(heic_args session_fixture 30 "$libs" session_fixture)
usage=$(heic_args session_fixture 0 "$libs" session_fixture)
unavailable=$(heic_args session_fixture 30 <(echo /dev/null/missing) session_fixture)
wrong_hash=$(heic_args session_fixture 30 "$libs" heic)
heic_policy "$launcher" "$fixture_args, $usage, $unavailable, $wrong_hash" heic-failures
hirsel test image_heif/checks --all -j 4 --test-timeout 300 --rerun \
    --grant Tasks --grant Clock --grant Fs \
    --grant 'Exec=target/heic.hdata heic' --grant 'Exec=target/heic-primary.hdata heic' \
    --grant 'Exec=target/heic-failures.hdata heic'
```

The crop law checks a real image through the launcher. The failure law
checks all three launcher exits, a crashing worker and timeout cleanup.
It expects the GCC trap signal on the host and its exit code (128 plus
signal number) from bubblewrap. Run this law without tracing the trap
in the PID namespace.
The peer checks that only hello arrived before its answer and that the
host closes without sending the image after a negative or malformed reply.

## Whole-image measurements

Use the same private working directory and worker policy as for the tests.
Build the helper in Release mode. Rebuild the reader after changing the
policy. For a container, substitute `verify-rgba` and `verify-jpeg` for
`rgba` and `jpeg`. From the repository root run

```bash
hirsel build image_heif/bench --release --json -o target/reader > target/reader.json
mapfile -t libs < target/heic-data/heic.libs
worker=$(< target/heic-data/heic.path)
digest=$(< target/heic-data/heic.sha256)
reader=(target/reader '--hirsel-exec=target/heic-primary.hdata heic')
"${reader[@]}" rgba "$worker" "$digest" "${libs[@]}" < still.heic > pixels.rgba
"${reader[@]}" jpeg "$worker" "$digest" "${libs[@]}" < still.heic > fitted.jpg
```

The first command that reads the still writes every displayed RGBA byte.
The second fits the original to 1568 by 1568 and writes a quality 85 JPEG.
Since `image_pipeline.photo` takes encoded bytes, both the JPEG workload and
its reference include a lossless QOI encode and decode. The `reference` mode
reads independently decoded opaque RGBA8 at 4000 by 3000 or 8000 by 6000
and runs only that same fit and encode path. It checks the handoff between
the two stages. Check the JPEG separately with another reader.
