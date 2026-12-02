#!/bin/sh
# Usage: test-vectors.sh WORK_DIR REFERENCE_DIR [hirsel test options]
set -eu
vectors=$(cd "$(dirname "$0")" && pwd)
compiler=${HIRSEL:-hirsel}
work=$1
reference=$2
shift 2
HIRSEL="$compiler" python3 "$vectors/prepare.py" "$work" "$reference"
"$compiler" lock "$work/image_core"
"$compiler" test "$work/image_core" --frozen "$@"
