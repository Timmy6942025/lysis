#!/bin/bash
# build.sh — build the Gate 3.1 Linux graphics samples:
#   out/sdl_render       x86-64 Linux dynamically-linked SDL2 renderer app
#   out/sdl_gl           x86-64 Linux dynamically-linked SDL2 + OpenGL app
#   out/vk_linux         x86-64 Linux dynamically-linked Vulkan (VK_KHR_xlib_surface) app
#   out/*_native         arm64 macOS baselines built from the same sources
# Links against generated stub .so files (correct DT_NEEDED + PLT imports); lysis ignores
# their contents and resolves each import against the host dylib/framework.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
ROOTFS="${ROOTFS:-$HOME/.capy/work/lysis-rootfs/ubuntu}"
LIB="$ROOTFS/usr/lib/x86_64-linux-gnu"
OUT="$HERE/out"
STUB="$OUT/stubs"
BLOOD_INC="$HERE/../../../src/ffi"
SRC="$HERE/src"
CC="${CC:-clang}"
LLD_LINK="${LLD_LINK:-ld.lld}"
NM="${NM:-llvm-nm}"
command -v "$NM" >/dev/null 2>&1 || NM=nm
BREW="${BREW:-$HOME/.homebrew}"

[ -f "$LIB/libc.so.6" ] || { echo "rootfs missing: run tools/rootfs/fetch_rootfs.sh (expected $LIB/libc.so.6)" >&2; exit 1; }
[ -f "$BREW/include/SDL2/SDL.h" ] || { echo "SDL2 headers missing under $BREW/include/SDL2" >&2; exit 1; }
mkdir -p "$OUT" "$STUB"

INC="-isystem $ROOTFS/usr/include -isystem $ROOTFS/usr/include/x86_64-linux-gnu -isystem $BREW/include -isystem $BREW/include/SDL2"
CFLAGS_X="--target=x86_64-linux-gnu -O2 -fPIE -fcf-protection=none -fno-stack-protector $INC"
SCRT="$LIB/Scrt1.o"
[ -f "$SCRT" ] || SCRT="$LIB/crt1.o"

make_stub() { # $1 = soname, $2 = symbol pattern (extended regex), $3 = list of undefined symbols
  local soname="$1" pat="$2" syms="$3"
  local sel asm_obj="$STUB/$(echo "$soname" | tr '.-' '__').o"
  sel="$(printf '%s\n' "$syms" | grep -E "^($pat)$" || true)"
  [ -n "$sel" ] || return 0
  {
    echo '.text'
    while IFS= read -r s; do
      [ -n "$s" ] || continue
      echo ".globl $s"
      echo ".type $s,@function"
      echo "$s:"
      echo "  xorl %eax, %eax"
      echo "  ret"
    done <<< "$sel"
  } > "$STUB/stub_$$.s"
  "$CC" --target=x86_64-linux-gnu -c "$STUB/stub_$$.s" -o "$asm_obj"
  "$LLD_LINK" -m elf_x86_64 -shared -soname "$soname" -o "$STUB/$soname" "$asm_obj"
  rm -f "$STUB/stub_$$.s"
}

build_guest() { # $1 = name, $2 = extra ld flags / libs (stub sonames after --)
  local name="$1"; shift
  local obj="$OUT/$name.o"
  "$CC" $CFLAGS_X -c "$SRC/$name.c" -o "$obj"
  local syms
  syms="$("$NM" -u "$obj" | awk '{print $NF}' | sed 's/@.*//' | sort -u)"
  make_stub "libSDL2-2.0.so.0" "SDL_.*" "$syms"
  make_stub "libGL.so.1" 'gl[A-Z].*' "$syms"
  make_stub "libvulkan.so.1" 'vk[A-Z].*' "$syms"
  make_stub "liblysisprobe.so" 'lysis_dyn_.*' "$syms"
  local libs=()
  for l in "$@"; do libs+=("-l:$l"); done
  "$LLD_LINK" -m elf_x86_64 -pie -dynamic-linker /lib64/ld-linux-x86-64.so.2 \
    -o "$OUT/$name" "$SCRT" "$LIB/crti.o" "$obj" \
    -L"$STUB" "${libs[@]}" \
    -L"$LIB" "$LIB/libc_nonshared.a" "-l:libc.so.6" "-l:libm.so.6" "$LIB/crtn.o"
  rm -f "$obj"
  echo "built $OUT/$name"
}

build_native() { # $1 = name, $2... = extra flags
  local name="$1"; shift
  "$CC" -O2 -DNATIVE_MACOS -I"$BREW/include/SDL2" -I"$BREW/include" \
    "$SRC/$name.c" "$@" -L"$BREW/lib" -Wl,-rpath,"$BREW/lib" -o "$OUT/${name}_native"
  echo "built $OUT/${name}_native"
}

build_guest sdl_render libSDL2-2.0.so.0 liblysisprobe.so
build_guest sdl_gl libSDL2-2.0.so.0 libGL.so.1 liblysisprobe.so
build_guest vk_linux libvulkan.so.1 liblysisprobe.so

build_native sdl_render -lSDL2
build_native sdl_gl -lSDL2 -Wl,-framework,OpenGL
build_native vk_linux "$ROOT/src/ffi/gfx_metal.m" -lMoltenVK \
  -Wl,-framework,Cocoa -Wl,-framework,QuartzCore -Wl,-framework,Metal
