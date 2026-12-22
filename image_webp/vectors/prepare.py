"""Run the pinned upstream libwebp directly to make the wrapper's test fixtures."""

import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import codec_vectors


TEST_DATA_REVISION = "06ddd96e276c2c638a72d39d3c0f340afd61978c"
# These stills also decode cropped and scaled.
SCALED = ("test", "lossless1", "lossy_alpha1")
# Upstream publishes no decoded output for these two.
EXCLUDED = {
    "bryce.webp": "24 million pixels, over the package's 16,777,216 cap",
    "lossless_big_random_alpha.webp": "14 MB of noise with no published output",
}
PAM = b"P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n"


def chunk(name, body):
    return name + struct.pack("<I", len(body)) + body + b"\0" * (len(body) % 2)


def webp(*chunks):
    return chunk(b"RIFF", b"WEBP" + b"".join(chunks))


def u24(value):
    return value.to_bytes(3, "little")


def extended(flags, width, height):
    return chunk(b"VP8X", struct.pack("<I", flags) + u24(width - 1) + u24(height - 1))


def still_vector(data):
    # The legacy VP8 vectors carry IART/ICOP/INAM chunks after the bitstream.
    # Simple WebP contains just the bitstream chunk. Keep its payload intact.
    name, size = struct.unpack_from("<4sI", data, 12)
    if name == b"VP8 ":
        return webp(data[12:20 + size + size % 2])
    return data


def published_pams(show):
    """The MD5 of each still's dwebp -pam output, from upstream's own lists."""
    pams = {}
    for line in show("libwebp_tests.md5").decode().splitlines():
        digest, name = line.split()
        if name.endswith(".webp.pam"):
            pams[name.removesuffix(".pam")] = digest
    # test_lossless.sh compares these with whole files.
    for i in range(16):
        pams[f"lossless_vec_1_{i}.webp"] = hashlib.md5(show("grid.pam")).hexdigest()
        pams[f"lossless_vec_2_{i}.webp"] = hashlib.md5(show("peak.pam")).hexdigest()
    pams["lossless_color_transform.webp"] = hashlib.md5(show("lossless_color_transform.pam")).hexdigest()
    return pams


def size(data):
    """Canvas or bitstream dimensions of a still WebP."""
    name = data[12:16]
    if name == b"VP8X":
        return int.from_bytes(data[24:27], "little") + 1, int.from_bytes(data[27:30], "little") + 1
    if name == b"VP8L":
        bits, = struct.unpack_from("<I", data, 21)
        return (bits & 0x3FFF) + 1, (bits >> 14 & 0x3FFF) + 1
    width, height = struct.unpack_from("<HH", data, 26)
    return width & 0x3FFF, height & 0x3FFF


def truncated(data):
    """Half of a simple still's bitstream inside a container that is itself valid."""
    name, length = struct.unpack_from("<4sI", data, 12)
    return webp(chunk(name, data[20:20 + length // 2]))


def frame(source, width, height, x, y, duration, flags):
    payload = b""
    at = 12
    while at < len(source):
        name, size = struct.unpack_from("<4sI", source, at)
        end = at + 8 + size + size % 2
        if name in (b"VP8 ", b"VP8L", b"ALPH"):
            payload += source[at:end]
        at = end
    header = b"".join(map(u24, (x // 2, y // 2, width - 1, height - 1, duration)))
    return chunk(b"ANMF", header + bytes([flags]) + payload)


def reference(executable, mode, infile, outfile):
    with outfile.open("wb") as target:
        subprocess.run([executable, mode, infile], stdout=target, check=True)


def main():
    work, libs, test_data, llvm = (Path(arg).resolve() for arg in sys.argv[1:])
    revision = subprocess.check_output(["git", "-C", test_data, "rev-parse", "HEAD"], text=True).strip()
    if revision != TEST_DATA_REVISION:
        raise SystemExit(f"expected libwebp test data at {TEST_DATA_REVISION}")
    vectors = Path(__file__).resolve().parent
    fixtures = codec_vectors.stage(os.environ.get("HIRSEL", "hirsel"), vectors, work)

    executable = work / "reference"
    subprocess.run([
        llvm / "bin/clang", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
        "-I", libs / "include", vectors / "reference.c",
        *(libs / f"lib{name}.a" for name in ("webpdemux", "webp", "sharpyuv")),
        "-lm", "-pthread", "-o", executable,
    ], check=True)
    def show(name):
        return subprocess.check_output(["git", "-C", test_data, "show", f"{TEST_DATA_REVISION}:{name}"])

    listed = subprocess.check_output(
        ["git", "-C", test_data, "ls-tree", "--name-only", TEST_DATA_REVISION], text=True).split()
    stills = {name for name in listed if name.endswith(".webp")}
    pams = published_pams(show)
    if stills != {*pams, *EXCLUDED} or {*pams} & {*EXCLUDED}:
        raise SystemExit(f"stills without a case or a reason: {sorted(stills ^ {*pams, *EXCLUDED})}")
    for name, reason in EXCLUDED.items():
        print(f"excluded {name}: {reason}")
    for name, digest in sorted(pams.items()):
        stem = name.removesuffix(".webp")
        source, rgba = fixtures / name, fixtures / f"{stem}.rgba"
        source.write_bytes(still_vector(show(name)))
        reference(executable, "still", source, rgba)
        actual = hashlib.md5(PAM % size(source.read_bytes()) + rgba.read_bytes()).hexdigest()
        if actual != digest:
            raise SystemExit(f"{name}: libwebp decodes to {actual}, upstream publishes {digest}")
        if stem in SCALED:
            reference(executable, "crop", source, fixtures / f"{stem}.scaled")
    (fixtures / "stills.list").write_text("".join(f"{name.removesuffix('.webp')}\n" for name in sorted(pams)))
    print(f"{len(pams)} stills match upstream")

    encode_input = fixtures / "encode.rgba"
    scaled = bytearray((fixtures / "lossy_alpha1.scaled").read_bytes())
    scaled[:4] = bytes([13, 7, 245, 0])
    encode_input.write_bytes(scaled)
    for mode in ("lossless", "quality"):
        reference(executable, mode, encode_input, fixtures / f"{mode}.webp")

    tiny = fixtures / "tiny.webp"
    tiny_input = fixtures / "tiny-input.rgba"
    tiny_input.write_bytes(scaled[:4 * 4 * 4])
    reference(executable, "tiny", tiny_input, tiny)
    reference(executable, "still", tiny, fixtures / "tiny.rgba")

    first = frame((fixtures / "lossless4.webp").read_bytes(), 256, 256, 2, 4, 30, 2)
    alpha = (fixtures / "lossy_alpha4.webp").read_bytes()
    second = frame(alpha, 100, 100, 48, 36, 70, 1)
    third = frame(alpha, 100, 100, 6, 8, 110, 2)
    animation = extended(0x12, 260, 260), chunk(b"ANIM", b"\0" * 6)
    for name, frames in (("animation", (first, second, third)), ("single-frame", (first,))):
        source = fixtures / (name + ".webp")
        source.write_bytes(webp(*animation, *frames))
        reference(executable, "animation", source, fixtures / (name + ".expected"))

    # Keep the first VP8L header but remove its entropy payload.
    corrupt = bytearray(first[:37])
    struct.pack_into("<I", corrupt, 4, 30)
    struct.pack_into("<I", corrupt, 28, 5)
    corrupt.append(0)
    (fixtures / "corrupt-animation.webp").write_bytes(webp(*animation, corrupt, second, third))
    for name in ("test", "lossless1"):
        damaged = fixtures / f"truncated-{name}.webp"
        damaged.write_bytes(truncated((fixtures / f"{name}.webp").read_bytes()))
        if subprocess.run([executable, "still", damaged], capture_output=True).returncode == 0:
            raise SystemExit(f"libwebp decodes {damaged.name}")
    (fixtures / "129-frames.webp").write_bytes(webp(*animation, *([second] * 129)))
    (fixtures / "bomb.webp").write_bytes(webp(extended(0, 50000, 50000)))


if __name__ == "__main__":
    main()
