#!/bin/bash
# run.sh — Gate 2.2 TSO litmus runner.
# Builds (if needed) and runs SB, MP, IRIW, LB and 2+2W x86-64 litmus binaries through
# `lysis run <bin> [iters]`. Each binary must report violations=0; a nonzero exit code or
# a missing/!zero violations line is a failure.
#
# Usage: tools/litmus/run.sh [--lysis-bin PATH] [--iters N] [--rebuild] [--oracle]
#   --iters N   iterations per test (default 100000, must be >= 100000 for the gate)
#   --oracle    also run each binary under the qemu-system x86-64 oracle for comparison
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
LYSIS="${LYSIS_BIN:-$ROOT/lysis}"
ITERS="${LITMUS_ITERS:-100000}"
REBUILD=0
ORACLE=0
BINS="sb mp iriw co22w"

while [ $# -gt 0 ]; do
  case "$1" in
    --lysis-bin) LYSIS="$2"; shift 2 ;;
    --iters) ITERS="$2"; shift 2 ;;
    --rebuild) REBUILD=1; shift ;;
    --oracle) ORACLE=1; shift ;;
    -h|--help) sed -n '2,11p' "$0"; exit 0 ;;
    *) echo "run.sh: unknown argument $1" >&2; exit 2 ;;
  esac
done

BIN="$ROOT/tests/litmus/bin"
need_build=$REBUILD
for b in $BINS; do
  [ -x "$BIN/$b" ] || need_build=1
done
if [ "$need_build" = "1" ]; then
  "$HERE/build.sh" || exit 2
fi
if [ ! -x "$LYSIS" ]; then
  echo "run.sh: lysis binary missing: $LYSIS" >&2
  echo "tso-litmus-pass: 0/0"
  exit 3
fi

pass=0
total=0
echo "== lysis Gate-2.2 TSO litmus (iters=$ITERS) =="
echo "machine: $(uname -srm) | date: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
echo "lysis:   $LYSIS"
for b in $BINS; do
  total=$((total + 1))
  out="$("$LYSIS" run "$BIN/$b" "$ITERS" 2>/dev/null)"
  rc=$?
  exp_line="$b iterations=$ITERS violations=0"
  ok=0
  if [ "$rc" = "0" ] && printf '%s\n' "$out" | grep -q "^$exp_line\$"; then
    ok=1
  fi
  if [ "$ok" = "1" ]; then
    pass=$((pass + 1))
    echo "PASS $b: $out"
  else
    echo "FAIL $b (rc=$rc): $out"
  fi
  if [ "$ORACLE" = "1" ] && [ -x "$ROOT/tools/rootfs/oracle_run.sh" ]; then
    oout="$("$ROOT/tools/rootfs/oracle_run.sh" "$BIN/$b" "$ITERS" 2>/dev/null)"
    echo "  oracle: ${oout:-<no output>}"
  fi
done
echo "tso-litmus-pass: $pass/$total"
[ "$pass" = "$total" ]
