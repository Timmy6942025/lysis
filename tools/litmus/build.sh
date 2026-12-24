#!/bin/bash
# build.sh — build the TSO litmus binaries (tests/litmus/*.c) as dynamically linked
# glibc x86-64 PIE binaries against the Ubuntu 24.04 rootfs (tools/rootfs/fetch_rootfs.sh).
# Output: tests/litmus/bin/<name>.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
ROOTFS="${ROOTFS:-$HOME/.capy/work/lysis-rootfs/ubuntu}"
SRC="$ROOT/tests/litmus"
OUT="${LITMUS_OUT:-$SRC/bin}"
LIB="$ROOTFS/usr/lib/x86_64-linux-gnu"
INC="-isystem $ROOTFS/usr/include -isystem $ROOTFS/usr/include/x86_64-linux-gnu"
mkdir -p "$OUT"
for src in "$SRC"/sb.c "$SRC"/mp.c "$SRC"/iriw.c "$SRC"/co22w.c; do
  [ -f "$src" ] || { echo "build.sh: missing $src" >&2; exit 2; }
  name="$(basename "$src" .c)"
  obj="$(mktemp "${TMPDIR:-/tmp}/lysis-litmus.XXXXXX.o")"
  clang --target=x86_64-linux-gnu -O2 -fPIE -fcf-protection=none -c $INC -o "$obj" "$src"
  SCRT="$LIB/Scrt1.o"
  [ -f "$SCRT" ] || SCRT="$LIB/crt1.o"
  ld.lld -m elf_x86_64 -pie -dynamic-linker /lib64/ld-linux-x86-64.so.2 \
    -o "$OUT/$name" "$SCRT" "$LIB/crti.o" "$obj" \
    -L"$LIB" "$LIB/libc_nonshared.a" "-l:libc.so.6" "$LIB/crtn.o"
  rm -f "$obj"
  echo "built $OUT/$name"
done
