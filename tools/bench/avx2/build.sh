#!/usr/bin/env bash
# Build the Gate-2.3 AVX2 benchmark suite:
#   out/<name>.x86_64.elf   static freestanding x86-64 Linux ELF (-mavx2 -O2)
#   out/<name>.arm64        native ARM64 NEON binary (-O2)
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT="${AVX2_OUT:-$DIR/out}"
CC="${CC:-clang}"
KERNELS="${AVX2_KERNELS:-saxpy dot blur matmul8}"

mkdir -p "$OUT"
if ! command -v "$CC" >/dev/null 2>&1; then
  echo "build.sh: clang not found (set CC=)" >&2
  exit 2
fi
if ! command -v ld.lld >/dev/null 2>&1; then
  echo "build.sh: ld.lld not found" >&2
  exit 2
fi

for b in $KERNELS; do
  src="$DIR/$b.c"
  if [ ! -f "$src" ]; then
    echo "build.sh: missing source $src" >&2
    exit 2
  fi
  "$CC" --target=x86_64-linux-gnu -O2 -mavx2 -ffp-contract=off -fno-vectorize -fno-slp-vectorize \
    -nostdlib -ffreestanding -fno-stack-protector -fno-builtin -fno-asynchronous-unwind-tables \
    -fPIE -Wl,-pie -static -fuse-ld=lld -DLYSIS_FREESTANDING -w \
    "$src" -o "$OUT/$b.x86_64.elf"
  "$CC" -O2 -arch arm64 -ffp-contract=off -fno-vectorize -fno-slp-vectorize -w \
    "$src" -o "$OUT/$b.arm64"
  chmod +x "$OUT/$b.x86_64.elf" "$OUT/$b.arm64"
done

echo "built avx2 benchmarks into $OUT: $KERNELS"
