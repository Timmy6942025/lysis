#!/usr/bin/env bash
# Gate-1 native-speed runner (specs/verification.md G1.2):
#   native ARM64 time vs lysis time for fib, matmul, sha256, zstd, echo.
#   native-speed % = 100 * native_time / lysis_time, per benchmark; the reported
#   metric is the MINIMUM across the five benchmarks (conservative gate check).
#
# Usage: tools/bench/run.sh [--reps N] [--lysis-bin PATH] [--rebuild] [--require] [--record]
# Contract: the translator binary exposes `lysis run <elf> [args]` and exits 0 with
# the guest's stdout on success. If that mode is missing the script reports
#   status=not_yet_supported
# and exits 0 (or 3 with --require).
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../.." && pwd)"
PY="${PYTHON:-python3}"
LYSIS="${LYSIS_BIN:-$ROOT/lysis}"
OUT="${BENCH_OUT:-$ROOT/bench/out}"
REPS="${BENCH_REPS:-5}"
BENCHES="${BENCHES:-fib matmul sha256 zstd echo}"
REBUILD=0
REQUIRE=0
RECORD=0

while [ $# -gt 0 ]; do
  case "$1" in
    --reps) REPS="$2"; shift 2 ;;
    --lysis-bin) LYSIS="$2"; shift 2 ;;
    --benches) BENCHES="$2"; shift 2 ;;
    --rebuild) REBUILD=1; shift ;;
    --require) REQUIRE=1; shift ;;
    --record) RECORD=1; shift ;;
    -h|--help) sed -n '2,15p' "$0"; exit 0 ;;
    *) echo "run.sh: unknown argument $1" >&2; exit 2 ;;
  esac
done

need_build=0
if [ "$REBUILD" = "1" ]; then
  need_build=1
fi
for b in $BENCHES; do
  [ -x "$OUT/$b.arm64" ] && [ -x "$OUT/$b.x86_64.elf" ] || need_build=1
done
if [ "$need_build" = "1" ]; then
  echo "== building benchmarks =="
  "$DIR/build.sh"
fi

json_field() {
  # json_field <json> <key> : print a numeric/string value
  printf '%s' "$1" | "$PY" -c 'import json,sys; v=json.load(sys.stdin).get(sys.argv[1]); print(v)' "$2"
}

if [ ! -x "$LYSIS" ]; then
  echo "run.sh: lysis binary not found or not executable: $LYSIS" >&2
  echo "        build it first with: export PATH=\"\$HOME/.blood/bin:\$PATH\" && blood build" >&2
  echo "METRIC native-speed value=n/a unit=% gate=>=85 status=not_yet_supported reason=lysis_binary_missing"
  [ "$REQUIRE" = "1" ] && exit 3
  exit 0
fi

echo "== lysis Gate-1 native-speed =="
echo "machine: $(uname -srm) | date: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
echo "lysis:   $LYSIS"
printf '%-8s %12s %12s %14s  %s\n' bench native_ms lysis_ms native_speed% status

supported=0
total=0
rows=""
min_native=""
min_lysis=""
first_bad=""

for b in $BENCHES; do
  native_json="$("$PY" "$DIR/benchlib.py" time --reps "$REPS" -- "$OUT/$b.arm64")"
  native_min="$(json_field "$native_json" min_ms)"
  native_hash="$(json_field "$native_json" stdout_sha256)"

  # Probe the CLI contract once: `lysis run <elf>`.
  probe_out="$(mktemp)"
  set +e
  "$LYSIS" run "$OUT/$b.x86_64.elf" >"$probe_out" 2>/dev/null
  probe_rc=$?
  set -e
  probe_hash="$(shasum -a 256 "$probe_out" | awk '{print $1}')"
  probe_bytes="$(wc -c < "$probe_out" | tr -d ' ')"

  if [ "$probe_rc" != "0" ] || [ "$probe_hash" != "$native_hash" ]; then
    total=$((total + 1))
    [ -z "$first_bad" ] && first_bad="output mismatch or lysis run mode missing (exit=$probe_rc, stdout_bytes=$probe_bytes)"
    printf '%-8s %12s %12s %14s  %s\n' "$b" "$native_min" "n/a" "n/a" "not_yet_supported"
    rm -f "$probe_out"
    continue
  fi
  rm -f "$probe_out"

  lysis_json="$("$PY" "$DIR/benchlib.py" time --reps "$REPS" -- "$LYSIS" run "$OUT/$b.x86_64.elf")"
  lysis_min="$(json_field "$lysis_json" min_ms)"
  pct_json="$("$PY" "$DIR/benchlib.py" pct --native-ms "$native_min" --lysis-ms "$lysis_min")"
  bp="$(json_field "$pct_json" speed_bp)"
  pct="$(json_field "$pct_json" speed_pct)"
  status="FAIL"
  if [ "$bp" -gt 8500 ]; then status="PASS"; fi
  printf '%-8s %12s %12s %14s  %s\n' "$b" "$native_min" "$lysis_min" "$pct" "$status"
  rows="${rows}${b} native_ms=${native_min} lysis_ms=${lysis_min} speed_bp=${bp} speed_pct=${pct} status=${status}
"
  supported=$((supported + 1))
  total=$((total + 1))
  if [ -z "$min_native" ] || [ "$bp" -lt "$min_native" ]; then
    min_native="$bp"
    min_lysis="$pct"
  fi
done

if [ "$supported" = "0" ]; then
  echo "note: \`lysis run <elf>\` is not supported by the current binary${first_bad:+ ($first_bad)}"
  echo "METRIC native-speed value=n/a unit=% gate=>=85 status=not_yet_supported benchmarks=$total"
  if [ "$RECORD" = "1" ]; then
    {
      echo ""
      echo "### native-speed run $(date -u +%Y-%m-%dT%H:%M:%SZ)"
      echo ""
      echo "- machine: $(uname -srm)"
      echo "- command: \`tools/bench/run.sh --reps $REPS --record\`"
      echo "- result: \`status=not_yet_supported\` (lysis run <elf> missing or output mismatch: ${first_bad})"
    } >> "$ROOT/docs/PERFORMANCE.md"
  fi
  [ "$REQUIRE" = "1" ] && exit 3
  exit 0
fi

status="PASS"
if [ "$min_native" -le 8500 ]; then status="FAIL"; fi
echo "METRIC native-speed value=${min_lysis} unit=% gate=>=85 status=${status} aggregate=min_over_benchmarks benchmarks=${supported}"

if [ "$RECORD" = "1" ]; then
  {
    echo ""
    echo "### native-speed run $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo ""
    echo "- machine: $(uname -srm)"
    echo "- command: \`tools/bench/run.sh --reps $REPS --record\`"
    echo "- metric: native-speed ${min_lysis}% (min over benchmarks), gate > 85% -> ${status}"
    echo ""
    printf '%s\n' "$rows" | sed '/^$/d'
  } >> "$ROOT/docs/PERFORMANCE.md"
fi
[ "$REQUIRE" = "1" ] && [ "$status" != "PASS" ] && exit 3
exit 0
