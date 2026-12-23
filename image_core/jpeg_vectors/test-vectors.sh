#!/bin/sh
# Usage: test-vectors.sh WORK_DIR REFERENCE_DIR [hirsel test options]
set -eu
vectors=$(cd "$(dirname "$0")" && pwd)
compiler=${HIRSEL:-hirsel}
work=$1
reference=$2
shift 2
HIRSEL="$compiler" python3 "$vectors/prepare.py" "$work" "$reference"
cd "$work"
"$compiler" lock image_core
"$compiler" test image_core --frozen --grant Fs \
    --exact hirsel.ai/image_core@1/tests/jpeg_decode_vectors \
    --exact hirsel.ai/image_core@1/tests/jpeg_areas_match_the_whole \
    --exact hirsel.ai/image_core@1/tests/jpeg_scratch_stays_within_its_budget \
    --exact hirsel.ai/image_core@1/tests/jpeg_encode_quality "$@"
