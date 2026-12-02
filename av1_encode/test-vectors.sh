#!/bin/sh
# Usage: test-vectors.sh WORK_DIR REFERENCE_DIR [hirsel test options]
set -eu
codec=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
compiler=${HIRSEL:-hirsel}
mkdir -p "$1"
work=$(CDPATH= cd -- "$1" && pwd)
reference=$2
shift 2
python3 "$codec/vectors/prepare.py" "$work" "$reference"
HIRSEL="$compiler" python3 "$codec/../ci/run-codec-vectors.py" "$work" av1_encode --exact hirsel.ai/av1_encode@1/tests/codec_vectors "$@"
