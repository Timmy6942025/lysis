#!/bin/bash
# cross_build.sh — cross-compile a C/asm kernel to x86-64 Linux ELF and x86-64
# macOS Mach-O (and optionally native arm64 macOS), then optionally run each
# under its execution oracle capturing stdout, stderr and exit code.
#
# Usage:
#   tools/cross/cross_build.sh [options] <src.c|src.S> [outdir]
#
# Options:
#   -n NAME          output basename (default: source basename without extension)
#   -o DIR           output directory (default: <src dir>/build)
#   --elf            build x86-64 Linux ELF            (default: on)
#   --macho          build x86-64 macOS Mach-O (Rosetta) (default: on)
#   --arm64          also build native arm64 macOS binary
#   --all            elf + macho + arm64
#   --no-elf / --no-macho / --no-arm64
#   --run            run each built binary; writes <name>.<kind>.out/.err/.rc
#   --oracle X       ELF oracle: auto|docker|qemu (default auto)
#   --quiet
#
# Files produced in outdir:
#   <name>.x86_64-linux.elf      static ELF64
#   <name>.x86_64-macos.macho    Mach-O (links libSystem, entry _start)
#   <name>.arm64-macos           native arm64 (only with --arm64/--all)
#   <name>.<kind>.out / .err / .rc   when --run
#
# Compilers: clang (Apple 21) for Mach-O/native, clang --target=x86_64-linux-gnu
# + ld.lld for ELF. Includes tools/cross/rt.h (freestanding syscall runtime).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"             # tools/cross
TOOLS="$(cd "$HERE/.." && pwd)"                   # tools
ORACLE_RUN="$TOOLS/oracle/run_oracle.sh"
DO_ELF=1; DO_MACHO=1; DO_ARM64=0; DO_RUN=0; QUIET=0; ORACLE=auto
NAME=""; OUTDIR=""
SRC=""
while [ $# -gt 0 ]; do
  case "$1" in
    -n) NAME="$2"; shift ;;
    -o) OUTDIR="$2"; shift ;;
    --elf) DO_ELF=1 ;;
    --no-elf) DO_ELF=0 ;;
    --macho) DO_MACHO=1 ;;
    --no-macho) DO_MACHO=0 ;;
    --arm64) DO_ARM64=1 ;;
    --no-arm64) DO_ARM64=0 ;;
    --all) DO_ARM64=1 ;;
    --run) DO_RUN=1 ;;
    --oracle) ORACLE="$2"; shift ;;
    --quiet) QUIET=1 ;;
    -h|--help) sed -n '2,32p' "$0"; exit 0 ;;
    -*) echo "cross_build: unknown option $1" >&2; exit 2 ;;
    *) if [ -z "$SRC" ]; then SRC="$1"; elif [ -z "$OUTDIR" ]; then OUTDIR="$1"; else echo "cross_build: extra arg $1" >&2; exit 2; fi ;;
  esac
  shift
done
[ -n "$SRC" ] || { echo "usage: cross_build.sh [options] <src.c|src.S> [outdir]" >&2; exit 2; }
[ -f "$SRC" ] || { echo "cross_build: no such source: $SRC" >&2; exit 2; }
case "$SRC" in /*) ;; *) SRC="$PWD/$SRC" ;; esac
SRCDIR="$(dirname "$SRC")"; BASE="$(basename "$SRC")"
[ -n "$NAME" ] || NAME="${BASE%.*}"
[ -n "$OUTDIR" ] || OUTDIR="$SRCDIR/build"
mkdir -p "$OUTDIR"
OUTDIR="$(cd "$OUTDIR" && pwd)"
EXT="${SRC##*.}"
SDK="$(xcrun --show-sdk-path 2>/dev/null || true)"

say() { [ "$QUIET" = 1 ] || echo "$@"; }
fail=0

build_elf() {
  local out="$OUTDIR/$NAME.x86_64-linux.elf"
  local extra=()
  if [ "$EXT" = "c" ]; then extra+=(-ffreestanding -DRT_FREESTANDING -I"$HERE"); fi
  if clang --target=x86_64-linux-gnu -O2 -mno-red-zone -nostdlib -fPIE -fuse-ld=lld \
        -Wl,-pie -static ${extra[@]+"${extra[@]}"} -Wl,-e,_start -o "$out" "$SRC" 2>"$OUTDIR/$NAME.elf.build.log"; then
    say "  built ELF   : $out"
  else
    echo "  FAILED ELF  : $(tail -3 "$OUTDIR/$NAME.elf.build.log" | tr '\n' ' ')" >&2; fail=1; return 1
  fi
}

build_macho() {
  local out="$OUTDIR/$NAME.x86_64-macos.macho"
  local extra=(-Wl,-e,__start -L"$SDK/usr/lib" -lSystem)
  if [ "$EXT" = "S" ]; then extra=(-Wl,-e,_start -L"$SDK/usr/lib" -lSystem); fi
  if clang -arch x86_64 -O2 -mno-red-zone -DRT_FREESTANDING -I"$HERE" "${extra[@]}" -o "$out" "$SRC" 2>"$OUTDIR/$NAME.macho.build.log"; then
    say "  built Mach-O: $out"
  else
    echo "  FAILED Mach-O: $(tail -3 "$OUTDIR/$NAME.macho.build.log" | tr '\n' ' ')" >&2; fail=1; return 1
  fi
}

build_arm64() {
  local out="$OUTDIR/$NAME.arm64-macos"
  local extra=(-Wl,-e,__start -L"$SDK/usr/lib" -lSystem)
  if [ "$EXT" = "S" ]; then extra=(-Wl,-e,_start -L"$SDK/usr/lib" -lSystem); fi
  if clang -O2 -DRT_FREESTANDING -I"$HERE" "${extra[@]}" -o "$out" "$SRC" 2>"$OUTDIR/$NAME.arm64.build.log"; then
    say "  built arm64 : $out"
  else
    echo "  FAILED arm64: $(tail -3 "$OUTDIR/$NAME.arm64.build.log" | tr '\n' ' ')" >&2; fail=1; return 1
  fi
}

run_one() { # kind bin oracle
  local kind="$1" bin="$2" orc="$3"
  local out="$OUTDIR/$NAME.$kind.out" err="$OUTDIR/$NAME.$kind.err" rcf="$OUTDIR/$NAME.$kind.rc"
  if [ "$kind" = "arm64" ]; then
    "$bin" >"$out" 2>"$err"; echo $? >"$rcf"
  else
    ORACLE="$orc" "$ORACLE_RUN" --oracle "$orc" "$bin" >"$out" 2>"$err"; echo $? >"$rcf"
  fi
  say "  ran  $kind : exit=$(cat "$rcf") stdout=$(wc -l <"$out" | tr -d ' ') lines"
}

[ "$DO_ELF" = 1 ] && build_elf
[ "$DO_MACHO" = 1 ] && build_macho
[ "$DO_ARM64" = 1 ] && build_arm64

if [ "$DO_RUN" = 1 ]; then
  [ "$DO_ELF" = 1 ] && [ -f "$OUTDIR/$NAME.x86_64-linux.elf" ] && run_one elf "$OUTDIR/$NAME.x86_64-linux.elf" "$ORACLE"
  [ "$DO_MACHO" = 1 ] && [ -f "$OUTDIR/$NAME.x86_64-macos.macho" ] && run_one macho "$OUTDIR/$NAME.x86_64-macos.macho" rosetta
  [ "$DO_ARM64" = 1 ] && [ -f "$OUTDIR/$NAME.arm64-macos" ] && run_one arm64 "$OUTDIR/$NAME.arm64-macos" native
  # Cross-oracle sanity: Mach-O (Rosetta) vs ELF (docker/qemu) must agree.
  if [ -f "$OUTDIR/$NAME.elf.out" ] && [ -f "$OUTDIR/$NAME.macho.out" ]; then
    if cmp -s "$OUTDIR/$NAME.elf.out" "$OUTDIR/$NAME.macho.out" && [ "$(cat "$OUTDIR/$NAME.elf.rc")" = "$(cat "$OUTDIR/$NAME.macho.rc")" ]; then
      say "  oracles agree (ELF == Mach-O)"
    else
      echo "  ORACLE MISMATCH: $NAME ELF vs Mach-O" >&2; diff "$OUTDIR/$NAME.macho.out" "$OUTDIR/$NAME.elf.out" | head -10 >&2; fail=1
    fi
  fi
fi
exit "$fail"
