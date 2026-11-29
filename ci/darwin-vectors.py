"""Run the codec vector manifests natively with the reference outputs from Linux."""

import os
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import codec_vectors


def run(work):
    compiler = os.environ["HIRSEL"]
    root = Path(__file__).resolve().parents[1]
    for name in ("av1", "video_yuv", "h264", "image_jpeg", "image_webp"):
        stage = work / name
        if not any((stage / "fixtures").iterdir()):
            raise ValueError(f"{stage}: missing reference outputs")
        codec_vectors.stage(compiler, root / name / "vectors", stage)
        member = stage / name
        subprocess.run([compiler, "lock", member], check=True)
        subprocess.run([
            compiler, "test", member, "--frozen", "--target", "aarch64-apple-darwin",
            "--rerun", "--test-timeout", "300",
        ], check=True)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
