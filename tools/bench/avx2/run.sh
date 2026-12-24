#!/usr/bin/env bash
# run.sh — Gate 2.3 AVX2 vs native ARM64 NEON comparison.
# Each benchmark prints `... ns=<kernel ns> h=<hash>` measured around the kernel loop
# only (initialization and checksum excluded). For each kernel we verify the lysis
# stdout equals native after removing ns, then compare the minimum reported kernel time
# over --reps. Prints per-kernel native ms, lysis ms, ratio % and
# `avx2-neon-speed: min% (P/T)` where P/T counts kernels at >= 90%.
#
# Usage: tools/bench/avx2/run.sh [--lysis-bin PATH] [--reps N] [--rebuild] [--kernels "a b"]
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../../.." && pwd)"
LYSIS="${LYSIS_BIN:-$ROOT/lysis}"
OUT="${AVX2_OUT:-$DIR/out}"
REPS="${BENCH_REPS:-3}"
KERNELS="${AVX2_KERNELS:-saxpy dot blur matmul8}"
REBUILD=0

while [ $# -gt 0 ]; do
  case "$1" in
    --reps) REPS="$2"; shift 2 ;;
    --lysis-bin) LYSIS="$2"; shift 2 ;;
    --kernels) KERNELS="$2"; shift 2 ;;
    --rebuild) REBUILD=1; shift ;;
    -h|--help) sed -n '2,9p' "$0"; exit 0 ;;
    *) echo "run.sh: unknown argument $1" >&2; exit 2 ;;
  esac
done

need=0
[ "$REBUILD" = "1" ] && need=1
for b in $KERNELS; do
  if [ ! -x "$OUT/$b.arm64" ] || [ ! -x "$OUT/$b.x86_64.elf" ]; then
    need=1
  else
    # Rebuild stale binaries whenever the benchmark source or a shared header changed.
    for src in "$DIR/$b.c" "$DIR/avx2_io.h" "$ROOT/bench/bench_io.h"; do
      if [ -f "$src" ] && { [ "$src" -nt "$OUT/$b.arm64" ] || [ "$src" -nt "$OUT/$b.x86_64.elf" ]; }; then
        need=1
      fi
    done
  fi
done
if [ "$need" = "1" ]; then
  "$DIR/build.sh"
fi

if [ ! -x "$LYSIS" ]; then
  echo "run.sh: lysis binary missing: $LYSIS" >&2
  echo "avx2-neon-speed: 0% (0/0)"
  exit 3
fi

strip_ns() {
  printf '%s' "$1" | sed -E 's/ ns=[0-9]+//'
}
get_ns() {
  printf '%s' "$1" | sed -nE 's/.* ns=([0-9]+).*/\1/p' | head -1
}

echo "== lysis Gate-2.3 AVX2 vs NEON =="
echo "machine: $(uname -srm) | date: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
echo "lysis:   $LYSIS"
printf '%-9s %12s %12s %10s  %s\n' kernel native_ms lysis_ms ratio% status

pass=0
total=0
min_pct=""
min_bp=0

for b in $KERNELS; do
  total=$((total + 1))
  native_out="$("$OUT/$b.arm64")"
  probe_out="$(mktemp)"
  set +e
  "$LYSIS" run "$OUT/$b.x86_64.elf" >"$probe_out" 2>/dev/null
  probe_rc=$?
  set -e
  lysis_out="$(cat "$probe_out")"
  rm -f "$probe_out"
  if [ "$probe_rc" != "0" ] || [ "$(strip_ns "$lysis_out")" != "$(strip_ns "$native_out")" ]; then
    echo "FAIL $b: output mismatch or lysis error (rc=$probe_rc)"
    echo "  native: $(strip_ns "$native_out")"
    echo "  lysis:  $(strip_ns "$lysis_out")"
    printf '%-9s %12s %12s %10s  %s\n' "$b" "n/a" "n/a" "n/a" "OUTPUT_MISMATCH"
    continue
  fi
  native_ns=""
  lysis_ns=""
  for _ in $(seq 1 "$REPS"); do
    v="$("$OUT/$b.arm64")"
    n="$(get_ns "$v")"
    if [ -z "$native_ns" ] || [ "$n" -lt "$native_ns" ]; then native_ns="$n"; fi
    v="$("$LYSIS" run "$OUT/$b.x86_64.elf")"
    n="$(get_ns "$v")"
    if [ -z "$lysis_ns" ] || [ "$n" -lt "$lysis_ns" ]; then lysis_ns="$n"; fi
  done
  native_ms="$(awk -v n="$native_ns" 'BEGIN{printf "%.3f", n/1000000}')"
  lysis_ms="$(awk -v n="$lysis_ns" 'BEGIN{printf "%.3f", n/1000000}')"
  pct="$(awk -v a="$native_ns" -v b="$lysis_ns" 'BEGIN{printf "%.2f", 100.0*a/b}')"
  bp="$(awk -v a="$native_ns" -v b="$lysis_ns" 'BEGIN{printf "%d", (10000.0*a/b)+0.5}')"
  status="FAIL"
  if [ "$bp" -ge 9000 ]; then
    status="PASS"
    pass=$((pass + 1))
  fi
  printf '%-9s %12s %12s %10s  %s\n' "$b" "$native_ms" "$lysis_ms" "$pct" "$status"
  if [ -z "$min_pct" ] || [ "$bp" -lt "$min_bp" ]; then
    min_pct="$pct"
    min_bp="$bp"
  fi
done

if [ -z "$min_pct" ]; then
  echo "avx2-neon-speed: 0% ($pass/$total)"
  exit 1
fi
echo "avx2-neon-speed: ${min_pct}% ($pass/$total)"
exit 0
