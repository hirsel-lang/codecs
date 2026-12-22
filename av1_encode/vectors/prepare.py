"""Fetch dav1d conformance inputs and generate expectations with direct C calls."""

from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tarfile
import tempfile

CODEC = Path(__file__).resolve().parents[1]
TEST_DATA = "61afa1ceb6029be1a8ea3f6b9c9a9672700f13bb"
# Each published MD5 is checked against the pinned dav1d build. These streams also run
# through the package: one for each picture format, size or call path in its wrapper.
DECODE = (
    "8-bit/issues/309_odd_width.ivf",
    "10-bit/argon/test5606.obu",
    "12-bit/data/00000686.ivf",
    # 16x16 frames decode with stack calls.
    "8-bit/size/av1-1-b8-01-size-16x16.ivf",
    "8-bit/film_grain/422_oddheight.ivf",
    "8-bit/film_grain/422_oddwidth.ivf",
    "8-bit/film_grain/clip_0.ivf",
    # Monochrome.
    "12-bit/argon/test15240.obu",
    # The layout and size change, and one packet can hold several pictures.
    "12-bit/argon/test15549_5522_4902.obu",
)
# dav1d publishes these MD5s without film grain, which the package always applies.
WITHOUT_GRAIN = {
    "8-bit/features/ccvb_film_grain.ivf",
    "10-bit/argon/test185_302.obu",
    "12-bit/argon/test15240.obu",
    "12-bit/argon/test15549_5522_4902.obu",
    "multi-bit/argon/test10100_579_8614.obu",
}
# Their frames are over the package's 8,847,360 pixel cap, so it must refuse them.
OVERSIZED = {"12-bit/argon/test16153.obu", "multi-bit/argon/test10218_6914.obu"}
# The package always decodes every layer of operating point 0 and every frame type.
FIXED_OPTIONS = ("--alllayers", "--oppoint", "--decodeframetype")
DEFAULTS = {(), ("--filmgrain", "1"), ("--limit=300",), ("--alllayers", "1", "--oppoint", "0")}


def run(*command, **options):
    return subprocess.run(command, check=True, **options)


def ivf_payloads(source):
    assert source[:4] == b"DKIF" and source[8:12] == b"AV01"
    offset = struct.unpack_from("<H", source, 6)[0]
    while offset < len(source):
        size, = struct.unpack_from("<I", source, offset)
        offset += 12
        assert offset + size <= len(source)
        yield source[offset : offset + size]
        offset += size


def leb128(source, offset):
    value = shift = 0
    while True:
        byte = source[offset]
        offset += 1
        value |= (byte & 127) << shift
        shift += 7
        if byte < 128:
            return value, offset


def write_leb128(value):
    out = bytearray()
    while True:
        out.append((value & 127) | (128 if value > 127 else 0))
        value >>= 7
        if not value:
            return bytes(out)


def annexb_payloads(source):
    """Annex B temporal units as low-overhead OBUs (AV1 §5.3, Annex B)."""
    offset = 0
    while offset < len(source):
        size, offset = leb128(source, offset)
        unit_end = offset + size
        packet = bytearray()
        while offset < unit_end:
            frame_size, offset = leb128(source, offset)
            frame_end = offset + frame_size
            while offset < frame_end:
                length, offset = leb128(source, offset)
                obu = source[offset : offset + length]
                offset += length
                header = 2 if obu[0] & 4 else 1
                payload = obu[header:]
                if obu[0] & 2:
                    # obu_size may be shorter than obu_length; the rest is padding.
                    size, at = leb128(obu, header)
                    payload = obu[at : at + size]
                packet += bytes([obu[0] | 2]) + obu[1:header] + write_leb128(len(payload)) + payload
            assert offset == frame_end
        assert offset == unit_end
        yield bytes(packet)


def section5_payloads(source):
    """Temporal units of a low-overhead OBU stream, each opened by a delimiter."""
    offset = start = 0
    while offset < len(source):
        header = source[offset]
        if header >> 3 & 15 == 2 and offset > start:
            yield source[start:offset]
            start = offset
        size, offset = leb128(source, offset + (2 if header & 4 else 1))
        offset += size
    yield source[start:offset]


def fuzz_payloads(source):
    """Packets as dav1d_fuzzer.c reads them: IVF framing that may end early."""
    offset = 32
    while offset + 12 <= len(source):
        size, = struct.unpack_from("<I", source, offset)
        offset += 12
        if size > len(source) - offset:
            return
        if size:
            yield source[offset : offset + size]
        offset += size


def published(corpus):
    """Every (stream, options, MD5) that dav1d's own test lists name."""
    for listing in sorted(corpus.rglob("meson.build")):
        folder = listing.parent.relative_to(corpus)
        text = listing.read_text()
        for name, digest in re.findall(
                r"\[\s*'[^']+',\s*files\('([^']+)'\),\s*'([0-9a-f]{32})'\s*,?\s*\]", text):
            yield str(folder / name), (), digest
        for name, options, digest in re.findall(
                r"'-i', files\('([^']+)'\),(.*?)'--verify', '([0-9a-f]{32})'\]", text, re.DOTALL):
            yield str(folder / name), tuple(re.findall(r"'([^']+)'", options)), digest


def pixel_frames(pictures):
    offset = 0
    while offset < len(pictures):
        width, height, depth, layout = struct.unpack_from("<IIII", pictures, offset)
        offset += 16
        cw = (width + 1) // 2 if layout in (1, 2) else width
        ch = (height + 1) // 2 if layout == 1 else height
        size = (width * height + (2 * cw * ch if layout else 0)) * (2 if depth > 8 else 1)
        assert offset + size <= len(pictures)
        yield pictures[offset : offset + size]
        offset += size


def svt_frame():
    # SvtAv1EncFastDecodeApiTest.cc's fill_frame at the pinned SVT release.
    pixels = bytearray()
    seed = 4321
    for i in range(128 * 128 * 3 // 2):
        seed = (seed * 1664525 + 1013904223) & 0xFFFFFFFF
        if i < 128 * 128:
            dx, dy = i % 128 - 64, i // 128 - 48
            pixels.append(48 + (((dx * dx + dy * dy) >> 4) & 127) + (seed >> 28))
        else:
            pixels.append(100 + ((i // 5) & 63) + (seed >> 29))
    return pixels


def reference_pictures(executable, mode, packets, stem):
    """Leave the framed packets and the C reference's pictures beside each other."""
    source, expected = stem.with_name(stem.name + ".av1"), stem.with_name(stem.name + ".yuv")
    source.write_bytes(b"".join(struct.pack("<I", len(packet)) + packet for packet in packets))
    run(executable, mode, source, expected)
    return expected.read_bytes()


def payloads(corpus, name):
    source = (corpus / name).read_bytes()
    if name.endswith(".ivf"):
        return ivf_payloads(source)
    return section5_payloads(source) if name.endswith("/section5.obu") else annexb_payloads(source)


def check_published(executable, corpus, scratch, case):
    index, (name, options, digest) = case
    stem = scratch / str(index)
    mode = "clean" if name in WITHOUT_GRAIN and not options else "decode"
    frames = list(pixel_frames(reference_pictures(executable, mode, payloads(corpus, name), stem)))
    if "--limit=300" in options:
        frames = frames[:300]
    actual = hashlib.md5(b"".join(frames)).hexdigest()
    for suffix in (".av1", ".yuv"):
        stem.with_name(stem.name + suffix).unlink()
    if not frames or actual != digest:
        raise RuntimeError(f"{name} {options}: {actual}, dav1d publishes {digest}")


def prepare_streams(executable, corpus, fixtures):
    listed = [case for case in published(corpus) if case[0] not in OVERSIZED]
    cases = []
    for case in listed:
        if case[1] in DEFAULTS:
            cases.append(case)
        elif case[1][0] in FIXED_OPTIONS:
            print(f"excluded {case[0]} {' '.join(case[1])}: the package fixes these options")
        else:
            raise RuntimeError(f"unknown dav1d options {case}")
    names = {name for name, _, _ in published(corpus)}
    streams = {str(path.relative_to(corpus)) for path in corpus.rglob("*") if path.suffix in (".ivf", ".obu")}
    if unlisted := streams ^ names:
        raise RuntimeError(f"streams without a published MD5: {sorted(unlisted)}")
    if unknown := ({*DECODE} | WITHOUT_GRAIN) - {name for name, _, _ in cases} | OVERSIZED - names:
        raise RuntimeError(f"cases dav1d does not list: {sorted(unknown)}")

    scratch = corpus.parent / "published"
    scratch.mkdir()
    with ThreadPoolExecutor(max_workers=os.cpu_count()) as executor:
        list(executor.map(lambda case: check_published(executable, corpus, scratch, case), enumerate(cases)))
    print(f"{len(cases)} dav1d cases match their published MD5")

    for name in DECODE:
        reference_pictures(executable, "decode", payloads(corpus, name), fixtures / Path(name).stem)
    damaged = sorted(path for kind in ("asan", "msan", "ubsan") for path in (corpus / "oss-fuzz" / kind).iterdir())
    for path in damaged:
        reference_pictures(executable, "damaged", fuzz_payloads(path.read_bytes()), fixtures / path.name)
    for name in sorted(OVERSIZED):
        reference_pictures(executable, "damaged", payloads(corpus, name), fixtures / Path(name).stem)
    write_list(fixtures / "decode.list", [Path(name).stem for name in DECODE])
    write_list(fixtures / "damaged.list", [path.name for path in damaged] + [Path(name).stem for name in sorted(OVERSIZED)])
    print(f"{len(DECODE)} streams and {len(damaged) + len(OVERSIZED)} damaged or oversized inputs for the package")


def write_list(path, names):
    if len({*names}) != len(names):
        raise RuntimeError(f"{path.name} repeats a case")
    path.write_text("".join(f"{name}\n" for name in names))


def main(work, reference):
    fixtures = work / "fixtures"
    fixtures.mkdir(parents=True, exist_ok=True)
    executable = work / "reference"
    llvm = Path(os.environ["LLVM_PREFIX"])
    run(llvm / "bin/clang", "-O2", "-I", reference,
        CODEC / "vectors/reference.c", reference / "libdav1d.a", reference / "libSvtAv1Enc.a",
        "-pthread", "-lm", "-o", executable)
    with tempfile.TemporaryDirectory(prefix="ref-dav1d-test-data.", dir="/tmp") as fresh:
        # DAV1D_TEST_DATA may name an existing clone that holds TEST_DATA.
        checkout = os.environ.get("DAV1D_TEST_DATA")
        if not checkout:
            checkout = fresh
            run("git", "init", "--quiet", checkout)
            run("git", "-C", checkout, "fetch", "--quiet", "--depth=1",
                "https://code.videolan.org/videolan/dav1d-test-data.git", TEST_DATA)
        corpus = Path(fresh) / "corpus"
        corpus.mkdir()
        archive = Path(fresh) / "corpus.tar"
        run("git", "-c", "gc.auto=0", "-C", checkout, "archive", "--output", archive, TEST_DATA)
        with tarfile.open(archive) as members:
            members.extractall(corpus, filter="data")
        prepare_streams(executable, corpus, fixtures)

    frame = svt_frame()
    for i, (avif, speed, fast, depth, count) in enumerate(((1, 6, 3, 8, 1), (0, 13, 2, 10, 20))):
        raw = frame if depth == 8 else b"".join(struct.pack("<H", x * 4) for x in frame)
        infile = fixtures / f"encode-{i}.yuv"
        infile.write_bytes(raw * count)
        run(executable, "encode", infile, fixtures / f"encode-{i}.av1",
            str(avif), str(speed), str(fast), str(depth))


if __name__ == "__main__":
    main(*(Path(value).resolve() for value in sys.argv[1:]))
