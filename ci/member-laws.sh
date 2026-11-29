#!/bin/bash
set -euo pipefail

target=$1
args=(--target "$target" --rerun --test-timeout 300)
members=(image_core video_packager)
case "$target" in
    x86_64-unknown-linux-gnu|aarch64-apple-darwin)
        members+=(h264 image_pipeline)
        ;;
    aarch64-unknown-linux-gnu)
        args+=(--emulator /usr/bin/qemu-aarch64 --sysroot /usr/aarch64-linux-gnu)
        ;;
    *) exit 2 ;;
esac
for member in "${members[@]}"; do
    "$HIRSEL" fetch "$member" --locked
    "$HIRSEL" laws check "$member" --frozen
    "$HIRSEL" test "$member" --frozen "${args[@]}"
done
