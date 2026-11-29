#!/bin/bash
set -euo pipefail

target=$1
digest=$2
archive="hirsel-$HIRSEL_VERSION-$target.tar.gz"
prefix="$RUNNER_TEMP/hirsel"

verify_asset() {
    local asset=$1 expected=$2
    cd "$RUNNER_TEMP"
    curl --proto '=https' --tlsv1.2 -fsSL \
        "https://github.com/hirsel-lang/hirsel/releases/download/$HIRSEL_VERSION/$asset" -o "$asset"
    printf '%s  %s\n' "$expected" "$asset" | shasum -a 256 -c -
}

(verify_asset "$archive" "$digest")
mkdir "$prefix"
tar -xzf "$RUNNER_TEMP/$archive" -C "$prefix"
rm "$RUNNER_TEMP/$archive"
test -x "$prefix/hirsel"
printf 'HIRSEL=%s\nHIRSEL_PREFIX=%s\n' "$prefix/hirsel" "$prefix" >> "$GITHUB_ENV"
printf '%s\n' "$prefix" "$prefix/bin" >> "$GITHUB_PATH"

if [[ $# == 3 ]]; then
    companion="hirsel-fixtures-$HIRSEL_VERSION-$target.tar.gz"
    (verify_asset "$companion" "$3")
    rm "$RUNNER_TEMP/$companion"
fi
