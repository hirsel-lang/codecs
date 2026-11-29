#!/usr/bin/env python3
"""Stage the conformance package and remux its pinned poster fixtures."""
import gzip
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import codec_vectors


def generate(fixtures):
    commands = fixtures.parent / "ffmpeg-commands.txt"

    def ffmpeg(*args):
        command = [
            "ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-filter_threads", "2",
            *map(str, args),
        ]
        with commands.open("a") as log:
            log.write(shlex.join(command) + "\n")
        subprocess.run(command, check=True)

    commands.write_text("")
    posters = Path(__file__).resolve().parent / "posters"
    for name in ("h264", "av1"):
        short = posters / f"{name}-short.mp4"
        large = fixtures / f"{name}.mp4"
        ffmpeg("-stream_loop", "-1", "-i", short, "-c", "copy", "-fs", "1000000000", large)
        if large.stat().st_size < 1_000_000_000:
            raise RuntimeError(f"{large} did not reach 1 GB")
        with gzip.open(posters / f"{name}.rgba.gz", "rb") as reference:
            with (fixtures / f"{name}.rgba").open("wb") as output:
                shutil.copyfileobj(reference, output)
    webm = fixtures / "av1.webm"
    ffmpeg("-i", posters / "av1-short.mp4", "-c", "copy", webm)


if __name__ == "__main__":
    work = Path(sys.argv[1]).resolve()
    vectors = Path(__file__).resolve().parent
    fixtures = codec_vectors.stage(os.environ.get("HIRSEL", "hirsel"), vectors, work)
    if "--stage-only" not in sys.argv[2:]:
        generate(fixtures)
