#!/bin/sh
set -eu
member=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec "$member/../ci/build-av1.sh" "${member##*/}" "$@"
