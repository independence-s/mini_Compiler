#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
rootfs="$root/.tools/riscv64-rootfs"
qemu="$root/.tools/qemu-riscv64-static"
proot="$root/.tools/proot"

if [[ ! -x "$qemu" || ! -x "$proot" || ! -x "$rootfs/bin/sh" ]]; then
    printf 'RISC-V shell is not prepared. See docs/riscv-shell.md.\n' >&2
    exit 1
fi

if [[ $# -eq 0 ]]; then
    set -- /bin/sh -l
fi

# Keep host-specific environment variables out of the Alpine shell.
exec env -i HOME=/root USER=root TERM="${TERM:-xterm}" PATH=/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin \
    MINIC_HOST_BINARY="/host-rootfs$root/build-llvm/minic" \
    PROOT_NO_SECCOMP=1 "$proot" -0 -r "$rootfs" -q "$qemu" -w /root \
    -b "$root/scripts/mini_compiler:/usr/local/bin/mini_compiler" \
    -b /proc -b /dev/null -b /dev/zero -b /dev/random -b /dev/urandom -b /dev/tty \
    "$@"
