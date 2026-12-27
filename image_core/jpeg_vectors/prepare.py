"""Generate sequential, progressive and restarted JPEGs with libjpeg-turbo."""

from itertools import product
import os
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import codec_vectors


def main(work, reference):
    vectors = Path(__file__).resolve().parent
    fixtures = codec_vectors.stage(os.environ.get("HIRSEL", "hirsel"), vectors, work)
    direct = work / "jpeg-reference"
    subprocess.run([
        os.environ.get("CC", "cc"), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
        "-I", reference, vectors / "reference.c", reference / "libjpeg.a", "-o", direct,
    ], check=True)

    def decode(path):
        subprocess.run([direct, "decode", path, path.with_suffix(".rgb"), "8"], check=True)

    baseline = (reference / "testimages" / "testorig.jpg").read_bytes()
    # A quantisation step so large that the transform leaves 16 bits.
    step = baseline.index(b"\xff\xdb") + 6
    # One grey block: a mean of -1000 and a first wave across of 1023, in steps
    # of 8. Neither fits between black and white, but their sum does in places.
    wave = b"".join([
        b"\xff\xd8\xff\xdb\0\x43\0", b"\x08" * 64,
        b"\xff\xc0\0\x0b\x08\0\x08\0\x08\x01\x01\x11\0",
        b"\xff\xc4\0\x14\0\x01", bytes(15), b"\x0a",
        b"\xff\xc4\0\x15\x10\0\x02", bytes(14), b"\x0a\0",
        b"\xff\xda\0\x08\x01\x01\0\0\x3f\0\x02\xe7\xfe\xff\0\xff\xd9",
    ])
    for name, packet in [
        ("upstream", baseline),
        ("wave", wave),
        ("steep", baseline[:step] + b"\xae" + baseline[step + 1:]),
        ("long-app", baseline[:2] + b"\xff\xe1\xff\xff" + bytes(65533) + baseline[2:]),
    ]:
        path = fixtures / f"{name}.jpg"
        path.write_bytes(packet)
        decode(path)

    ppm = (reference / "testimages" / "testorig.ppm").read_bytes()
    magic, dimensions, depth, pixels = ppm.split(b"\n", 3)
    assert magic == b"P6" and depth == b"255"
    width, height = map(int, dimensions.split())
    assert len(pixels) == 3 * width * height
    rgb = fixtures / "source.rgb"
    rgb.write_bytes(pixels)
    for mode in range(8):
        path = fixtures / f"{mode}.jpg"
        subprocess.run([
            direct, "encode", rgb, path, str(mode), str(width), str(height), "95",
            "221111" if mode & 1 else "111111",
        ], check=True)
        decode(path)

    # Luma and chroma factors, across and down, for sizes around the smallest smoothed one.
    samplings = [
        "441111", "411111", "141111", "421111", "241111", "121111", "211111",
        "221111", "222111", "221221", "221222", "112222", "111122", "444141",
    ]
    sizes = [(1, 1), (3, 5), (4, 9), (5, 4), (6, 3), (35, 37)]
    for index, (sampling, (w, h)) in enumerate(product(samplings, sizes)):
        rgb = fixtures / "part.src"
        rgb.write_bytes(b"".join(
            pixels[3 * ((y + 40) * width + 60):3 * ((y + 40) * width + 60 + w)] for y in range(h)))
        path = fixtures / f"sampling-{index}.jpg"
        subprocess.run([
            direct, "encode", rgb, path, "0", str(w), str(h), "95", sampling,
        ], check=True)
        decode(path)

    photo = (fixtures / "upstream.rgb").read_bytes()[8:]
    crop = b"".join(photo[3 * (y * width + 37):3 * (y * width + 101)] for y in range(21, 81))
    text = bytearray()
    for y in range(60):
        for x in range(64):
            cell = (y // 12) * 8 + x // 8
            glyph = (cell + 1) * 0x9E3779B97F4A7C15 & ((1 << 64) - 1)
            gx, gy = x % 8, y % 12
            ink = 1 <= gx < 6 and 2 <= gy < 10 and (glyph >> ((gy - 2) * 5 + gx - 1)) & 1
            text += b"\x28\x5a\xc8" if y < 12 else b"\x14\x14\x14" if ink else b"\xff\xff\xff"
    for name, source, w, h, quality in [
        ("photo40", photo, width, height, 40),
        ("photo60", photo, width, height, 60),
        ("crop60", crop, 64, 60, 60),
        ("flat40", bytes([31, 120, 200]) * (64 * 60), 64, 60, 40),
        ("text40", text, 64, 60, 40),
        ("text60", text, 64, 60, 60),
    ]:
        rgb = fixtures / f"{name}.src"
        rgb.write_bytes(source)
        target = fixtures / f"{name}.jpg"
        subprocess.run([
            direct, "encode", rgb, target, "1", str(w), str(h), str(quality), "221111",
        ], check=True)
        decode(target)
        target.unlink()


if __name__ == "__main__":
    main(*(Path(argument).resolve() for argument in sys.argv[1:]))
