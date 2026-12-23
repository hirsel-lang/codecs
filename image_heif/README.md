# HEIC

**Unreleased.** HEVC patent review is still open for each target platform.
Only source, build instructions and test data are available. Do not distribute
the helper or its libraries, upload build artifacts, tag or release this work
until that review is complete.

The [native helper](helper/README.md) probes a primary HEVC still image and
returns native sample planes over pipes. It has no host integration or process
isolation yet. Use only trusted test data. These samples need further colour
and orientation handling before display.
