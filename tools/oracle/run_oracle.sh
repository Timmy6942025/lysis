#!/bin/bash
# run_oracle.sh — run an x86-64 test binary on this Mac through an execution oracle.
#
#   tools/oracle/run_oracle.sh [--oracle auto|rosetta|docker|qemu|rosetta-linux] <binary> [args...]
#
# Dispatch:
#   Mach-O x86-64  -> Rosetta 2            (`arch -x86_64`)
#   ELF x86-64     -> Docker linux/amd64 (fast, needs Docker daemon)
#                     else qemu-system-x86_64 full-system boot (fallback, always works)
#                     else RosettaLinux (`/Library/Apple/usr/libexec/oah/RosettaLinux/rosetta`)
# stdout/stderr pass through; the process exit status is the program's.
#
# Env:
#   ORACLE=auto|rosetta|docker|qemu|rosetta-linux   (default auto)
#   VERBOSE=1  print the oracle chosen to stderr.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
ORACLE="${ORACLE:-auto}"
if [ "${1:-}" = "--oracle" ]; then ORACLE="$2"; shift 2; fi
BIN="${1:?usage: run_oracle.sh [--oracle ...] <binary> [args...]}"
shift || true
[ -f "$BIN" ] || { echo "run_oracle: no such file: $BIN" >&2; exit 127; }
case "$BIN" in /*) ;; *) BIN="$PWD/$BIN" ;; esac

FT="$(file -b "$BIN")"
IS_MACHO=0; IS_ELF=0; IS_X86=0
case "$FT" in *Mach-O*) IS_MACHO=1 ;; *ELF*) IS_ELF=1 ;; esac
case "$FT" in *x86_64*|*x86-64*) IS_X86=1 ;; esac
if [ "$IS_X86" = 0 ]; then echo "run_oracle: $BIN is not x86-64 ($FT)" >&2; exit 126; fi

docker_ready() {
  [ -S "/Users/$USER/.docker/run/docker.sock" ] || [ -S "$HOME/.docker/run/docker.sock" ] || return 1
  local d=/usr/local/bin/docker; [ -x "$d" ] || d="$(command -v docker 2>/dev/null || true)"
  [ -n "$d" ] || return 1
  "$d" version >/dev/null 2>&1
}

if [ "$ORACLE" = auto ]; then
  if [ "$IS_MACHO" = 1 ]; then ORACLE=rosetta
  elif docker_ready; then ORACLE=docker
  else ORACLE=qemu
  fi
fi
[ "${VERBOSE:-0}" = 1 ] && echo "run_oracle: $ORACLE <- $BIN" >&2

case "$ORACLE" in
  rosetta)
    [ "$IS_MACHO" = 1 ] || { echo "run_oracle: rosetta needs a Mach-O x86-64 binary" >&2; exit 126; }
    exec arch -x86_64 "$BIN" "$@"
    ;;
  docker)
    [ "$IS_ELF" = 1 ] || { echo "run_oracle: docker needs an ELF x86-64 binary" >&2; exit 126; }
    D=/usr/local/bin/docker; [ -x "$D" ] || D=docker
    dir="$(dirname "$BIN")"; base="$(basename "$BIN")"
    exec "$D" run --rm --platform linux/amd64 -v "$dir:/work:ro" -w /work alpine:3.20 "./$base" "$@"
    ;;
  qemu)
    [ "$IS_ELF" = 1 ] || { echo "run_oracle: qemu needs an ELF x86-64 binary" >&2; exit 126; }
    exec "$HERE/qemu_run.sh" "$BIN" "$@"
    ;;
  rosetta-linux)
    R=/Library/Apple/usr/libexec/oah/RosettaLinux/rosetta
    [ -x "$R" ] || { echo "run_oracle: RosettaLinux not found at $R" >&2; exit 126; }
    exec "$R" "$BIN" "$@"
    ;;
  *) echo "run_oracle: unknown oracle '$ORACLE'" >&2; exit 2 ;;
esac
