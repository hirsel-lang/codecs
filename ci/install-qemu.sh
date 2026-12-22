#!/bin/bash
set -euo pipefail

# qemu-user_11.1.3+ds-1_amd64.deb from Debian Snapshot.
url=https://snapshot.debian.org/file/df5ab4a6de0ab31b9a5215eb03929285dcbe4d7e
digest=5fa915e759f314400cf7d64a2745747e6baa50a180c938b3e8d281ce57ede452
deb="$RUNNER_TEMP/qemu-user.deb"
root="$RUNNER_TEMP/qemu-user"

curl --proto '=https' --tlsv1.2 -fsSL "$url" -o "$deb"
printf '%s  %s\n' "$digest" "$deb" | sha256sum --check --strict -
mkdir "$root"
dpkg-deb -x "$deb" "$root"
rm "$deb"
test -x "$root/usr/bin/qemu-aarch64"

# The test programs are dynamic, and the cross C library is outside the loader's default paths.
sudo ln -s /usr/aarch64-linux-gnu/lib/ld-linux-aarch64.so.1 /lib/ld-linux-aarch64.so.1
sudo ln -s /usr/aarch64-linux-gnu/lib /lib/aarch64-linux-gnu

magic='\x7fELF\x02\x01\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x02\x00\xb7\x00'
mask='\xff\xff\xff\xff\xff\xff\xff\x00\xff\xff\xff\xff\xff\xff\xff\xff\xfe\xff\xff\xff'
printf '%s' ":qemu-aarch64:M::$magic:$mask:$root/usr/bin/qemu-aarch64:OF" |
    sudo tee /proc/sys/fs/binfmt_misc/register > /dev/null
