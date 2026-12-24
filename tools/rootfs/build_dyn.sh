#!/bin/bash
# build_dyn.sh — build the dynamically linked glibc test binaries in tools/rootfs/src
# against the Ubuntu 24.04 x86-64 rootfs (fetch_rootfs.sh). Outputs land in tools/rootfs/bin.
# Links with crt1.o + libc.so.6 directly (no gcc crtbegin/libgcc needed).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOTFS="${ROOTFS:-$HOME/.capy/work/lysis-rootfs/ubuntu}"
OUT="$HERE/bin"
LIB="$ROOTFS/usr/lib/x86_64-linux-gnu"
INC="-isystem $ROOTFS/usr/include -isystem $ROOTFS/usr/include/x86_64-linux-gnu"
mkdir -p "$OUT"
for src in "$HERE"/src/*.c; do
  name="$(basename "$src" .c)"
  obj="$(mktemp "${TMPDIR:-/tmp}/lysis-dyn.XXXXXX.o")"
  clang --target=x86_64-linux-gnu -O2 -fPIE -fcf-protection=none -c $INC -DRT_DYN=1 -o "$obj" "$src"
  libs=("$LIB/libc_nonshared.a" "-l:libc.so.6")
  ldflags=()
  case "$name" in
    math_dyn) libs+=("-l:libm.so.6") ;;
    manyargs_dyn) ldflags+=("--unresolved-symbols=ignore-all") ;;
  esac
  SCRT="$LIB/Scrt1.o"
  [ -f "$SCRT" ] || SCRT="$LIB/crt1.o"
  ld.lld -m elf_x86_64 -pie -dynamic-linker /lib64/ld-linux-x86-64.so.2 \
    ${ldflags[@]+"${ldflags[@]}"} -o "$OUT/$name" "$SCRT" "$LIB/crti.o" "$obj" \
    -L"$LIB" ${libs[@]+"${libs[@]}"} "$LIB/crtn.o"
  rm -f "$obj"
  echo "built $OUT/$name"
done
