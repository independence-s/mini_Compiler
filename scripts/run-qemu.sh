#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 ]]; then
    printf 'Usage: %s <MiniC source file>\n' "$0" >&2
    exit 2
fi
source_file=$1
if [[ ! -f "$source_file" || ! -r "$source_file" ]]; then
    printf 'Cannot read source file: %s\n' "$source_file" >&2
    exit 2
fi

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build="$root/build-llvm"
for tool in cmake llvm-config-14; do
    if ! command -v "$tool" >/dev/null; then
        printf 'Required tool not found: %s\n' "$tool" >&2
        exit 1
    fi
done

qemu=${QEMU_RISCV64:-}
if [[ -z "$qemu" && -x "$root/.tools/qemu-riscv64-static" ]]; then
    qemu="$root/.tools/qemu-riscv64-static"
fi
if [[ -z "$qemu" ]]; then
    qemu=$(command -v qemu-riscv64 || command -v qemu-riscv64-static || true)
    if [[ -z "$qemu" && -x "$build/qemu-riscv64-static" ]]; then
        qemu="$build/qemu-riscv64-static"
    fi
fi
if [[ -z "$qemu" ]] || ! command -v "$qemu" >/dev/null; then
    printf 'RV64 QEMU not found. Place qemu-riscv64-static in .tools/ or set QEMU_RISCV64.\n' >&2
    exit 1
fi

# Configure on the first run; rebuild incrementally so source edits take effect.
if [[ ! -f "$build/CMakeCache.txt" ]]; then
    cmake -S "$root" -B "$build" -G Ninja -DLLVM_DIR="$(llvm-config-14 --cmakedir)" >&2
fi
cmake --build "$build" --target minic >&2

work=$(mktemp -d "${TMPDIR:-/tmp}/minic-rv64.XXXXXX")
trap 'rm -rf -- "$work"' EXIT

"$build/minic" "$source_file" -o "$work/program"
"$qemu" "$work/program"
