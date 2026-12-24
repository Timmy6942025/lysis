#!/usr/bin/env bash
# Build the Gate-1 benchmark suite:
#   - bench/out/<name>.arm64        native ARM64 (macOS) binary, libc main
#   - bench/out/<name>.x86_64.elf   static freestanding x86-64 Linux ELF (_start + raw syscalls)
# Same C source for both; output is byte-identical and compared by run.sh.
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../.." && pwd)"
OUT="${BENCH_OUT:-$ROOT/bench/out}"
CC="${CC:-clang}"
BENCHES="${BENCHES:-fib matmul sha256 zstd echo}"

mkdir -p "$OUT"

if ! command -v "$CC" >/dev/null 2>&1; then
  echo "build.sh: clang not found (set CC=)" >&2
  exit 2
fi
if ! command -v ld.lld >/dev/null 2>&1; then
  echo "build.sh: ld.lld not found (install lld or add it to PATH)" >&2
  exit 2
fi

for b in $BENCHES; do
  src="$ROOT/bench/$b.c"
  if [ ! -f "$src" ]; then
    echo "build.sh: missing source $src" >&2
    exit 2
  fi
  "$CC" --target=x86_64-linux-gnu -O2 -nostdlib -ffreestanding \
    -fno-stack-protector -fno-builtin -fno-asynchronous-unwind-tables -fPIE \
    -Wl,-pie -static -fuse-ld=lld -DLYSIS_FREESTANDING -w \
    "$src" -o "$OUT/$b.x86_64.elf"
  "$CC" -O2 -arch arm64 -w "$src" -o "$OUT/$b.arm64"
  chmod +x "$OUT/$b.x86_64.elf" "$OUT/$b.arm64"
done

echo "built benchmarks into $OUT: $BENCHES"
