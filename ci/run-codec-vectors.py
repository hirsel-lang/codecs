"""Run codec conformance laws against prepared reference outputs."""

import os
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import codec_vectors


def run(members, args):
    compiler = os.environ["HIRSEL"]
    root = Path(__file__).resolve().parents[1]
    for name, stage in members:
        if not any((stage / "fixtures").iterdir()):
            raise ValueError(f"{stage}: missing reference outputs")
        vectors = "jpeg_vectors" if name == "image_core" else "vectors"
        codec_vectors.stage(compiler, root / name / vectors, stage)
        subprocess.run([compiler, "lock", name], cwd=stage, check=True)
        grants = {
            "av1_encode": ["hirsel.ai/av1_decode@1/av1_decode/DecoderCodec",
                           "hirsel.ai/av1_encode@1/av1_encode/EncoderCodec"],
            "video_yuv": ["hirsel.ai/video_yuv@1/video_yuv/Yuv"],
            "h264": ["hirsel.ai/h264@1/h264/H264"],
            "image_core": [],
            "image_webp": ["hirsel.ai/image_webp@1/webp/Webp"],
        }[name]
        command = [
            compiler, "test", name, "--frozen", "--grant", "Fs", *args,
        ]
        if name == "h264":
            command.extend(["--grant", "Stdout"])
        for grant in grants:
            command.extend(["--grant", f"Foreign={grant}"])
        subprocess.run(command, cwd=stage, check=True)


if __name__ == "__main__":
    work = Path(sys.argv[1]).resolve()
    if len(sys.argv) > 2:
        run([(sys.argv[2], work)], sys.argv[3:])
    else:
        # Darwin cannot link the Contained module in image_webp.
        names = ("av1_encode", "video_yuv", "h264", "image_core")
        run([(name, work / name) for name in names],
            ["--all", "--target", "aarch64-apple-darwin", "--rerun", "--test-timeout", "300"])
