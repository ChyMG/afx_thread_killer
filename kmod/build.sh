#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
PROJECT="$(cd "$ROOT/.." && pwd)"
KMI="${1:-${KMI:-}}"

if [ -z "$KMI" ]; then
    echo "usage: KDIR=/path/to/kernel/build $0 <kmi>" >&2
    echo "kmi: 5.10-android12 5.10-android13 5.15-android13 5.15-android14 6.1-android14 6.6-android15 6.12-android16 6.18-android17" >&2
    exit 2
fi

if [ -z "${KDIR:-}" ]; then
    echo "KDIR is not set; point it to the prepared Android kernel build directory" >&2
    exit 2
fi

if [ ! -d "$KDIR" ]; then
    echo "kernel build directory not found: $KDIR" >&2
    exit 2
fi

make -C "$KDIR" M="$ROOT" ARCH=arm64 CROSS_COMPILE="${CROSS_COMPILE:-aarch64-linux-gnu-}" LLVM="${LLVM:-1}" modules
mkdir -p "$PROJECT/module/ko"
cp "$ROOT/afx_killer.ko" "$PROJECT/module/ko/afx_killer_${KMI}.ko"
echo "built: $PROJECT/module/ko/afx_killer_${KMI}.ko"
