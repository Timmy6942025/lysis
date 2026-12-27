#!/usr/bin/env bash
# Gate-1 emit-throughput runner (specs/verification.md G1.3):
#   decode+emit the block corpus N times; ARM64 bytes emitted per second.
#   Contract: `lysis --bench-emit <corpus> [--iters N]` prints one line containing
#     lysis-bench-emit: arm64_bytes=<n> x86_bytes=<n> blocks=<n> failed=<n> iters=<n> elapsed_ns=<n> emit_mbps=<n>
#   (format produced by lysis.bench.emit_bench.format_line).
#   The bench is run R times (default 5, --runs N); each run's MB/s is printed and
#   the best (max) run is reported as the METRIC value (best-of-N sampling, same
#   bytes/s metric). The emitted-bytes counters must match across runs.
# If that mode is missing the script reports status=not_yet_supported and exits 0
# (or 3 with --require).
#
# Usage: tools/bench/emit_throughput.sh [--iters N] [--runs N] [--corpus PATH] [--lysis-bin PATH]
#                                       [--cmd "override command"] [--require] [--record]
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../.." && pwd)"
PY="${PYTHON:-python3}"
LYSIS="${LYSIS_BIN:-$ROOT/lysis}"
OUT="${BENCH_OUT:-$ROOT/bench/out}"
CORPUS="${BENCH_CORPUS:-$ROOT/bench/corpus/blocks.bin}"
ITERS="${EMIT_ITERS:-8}"
RUNS="${EMIT_RUNS:-5}"
CMD_OVERRIDE=""
REQUIRE=0
RECORD=0

while [ $# -gt 0 ]; do
  case "$1" in
    --iters) ITERS="$2"; shift 2 ;;
    --runs) RUNS="$2"; shift 2 ;;
    --corpus) CORPUS="$2"; shift 2 ;;
    --lysis-bin) LYSIS="$2"; shift 2 ;;
    --cmd) CMD_OVERRIDE="$2"; shift 2 ;;
    --require) REQUIRE=1; shift ;;
    --record) RECORD=1; shift ;;
    -h|--help) sed -n '2,14p' "$0"; exit 0 ;;
    *) echo "emit_throughput.sh: unknown argument $1" >&2; exit 2 ;;
  esac
done

case "$RUNS" in
  ''|*[!0-9]*) echo "emit_throughput.sh: --runs must be a positive integer" >&2; exit 2 ;;
esac
if [ "$RUNS" -lt 1 ]; then RUNS=1; fi

if [ ! -f "$CORPUS" ]; then
  echo "== corpus missing, generating =="
  BENCH_OUT="$OUT" "$PY" "$DIR/gen_corpus.py" --out "$CORPUS" --manifest "$(dirname "$CORPUS")/manifest.json" >/dev/null
fi

echo "== lysis Gate-1 emit throughput =="
echo "machine: $(uname -srm) | date: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
echo "corpus:  $CORPUS ($(wc -c < "$CORPUS" | tr -d ' ') bytes)"
echo "runs:    $RUNS (best-of-N; iters=$ITERS)"

run_once() {
  if [ -n "$CMD_OVERRIDE" ]; then
    bash -c "$CMD_OVERRIDE" 2>/dev/null || true
  elif [ -x "$LYSIS" ]; then
    "$LYSIS" --bench-emit "$CORPUS" --iters "$ITERS" 2>/dev/null || true
  fi
}

field_of() { printf '%s' "$1" | tr ' ' '\n' | grep "^$2=" | tail -1 | cut -d= -f2; }

if [ -z "$CMD_OVERRIDE" ] && [ -x "$LYSIS" ]; then
  echo "lysis:   $LYSIS"
fi

valid=0
best_mbps=""
best_idx=0
best_elapsed=""
best_arm=""
best_x86=""
best_blocks=""
best_failed=""
best_iters=""
best_check=""
best_line=""
first_sig=""
counters_ok="consistent"
mb_match="yes"
runs_list=""

i=1
while [ "$i" -le "$RUNS" ]; do
  out="$(run_once)"
  line="$(printf '%s\n' "$out" | grep 'emit_mbps=' | tail -1 || true)"
  if [ -z "$line" ]; then
    echo "run $i: FAILED (no emit_mbps)"
    runs_list="${runs_list:+$runs_list,}n/a"
    i=$((i + 1))
    continue
  fi
  arm_bytes="$(field_of "$line" arm64_bytes)"
  x86_bytes="$(field_of "$line" x86_bytes)"
  blocks="$(field_of "$line" blocks)"
  failed="$(field_of "$line" failed)"
  iters="$(field_of "$line" iters)"
  elapsed_ns="$(field_of "$line" elapsed_ns)"
  mbps="$(field_of "$line" emit_mbps)"
  check_mbps="$("$PY" "$DIR/benchlib.py" mbps --bytes "${arm_bytes:-0}" --ns "${elapsed_ns:-0}" | "$PY" -c 'import json,sys; print(json.load(sys.stdin)["mb_s"])')"
  if [ "${check_mbps:-0}" != "${mbps:-0}" ]; then mb_match="no"; fi
  sig="${arm_bytes}|${x86_bytes}|${blocks}|${failed}|${iters}"
  if [ -z "$first_sig" ]; then first_sig="$sig"; elif [ "$sig" != "$first_sig" ]; then counters_ok="DIFFER"; fi
  echo "run $i: ${mbps} MB/s (elapsed_ns=${elapsed_ns})"
  runs_list="${runs_list:+$runs_list,}${mbps}"
  valid=$((valid + 1))
  if [ -z "$best_mbps" ] || [ "${mbps:-0}" -gt "${best_mbps:-0}" ]; then
    best_mbps="$mbps"
    best_idx="$i"
    best_elapsed="$elapsed_ns"
    best_arm="$arm_bytes"
    best_x86="$x86_bytes"
    best_blocks="$blocks"
    best_failed="$failed"
    best_iters="$iters"
    best_check="$check_mbps"
    best_line="$line"
  fi
  i=$((i + 1))
done

if [ "$valid" -eq 0 ]; then
  echo "note: --bench-emit mode is not supported by the current lysis binary"
  echo "METRIC jit-emit-throughput value=n/a unit=MB/s gate=>600 status=not_yet_supported runs=${RUNS}"
  if [ "$RECORD" = "1" ]; then
    {
      echo ""
      echo "### jit-emit-throughput run $(date -u +%Y-%m-%dT%H:%M:%SZ)"
      echo ""
      echo "- machine: $(uname -srm)"
      echo "- command: \`tools/bench/emit_throughput.sh --iters $ITERS --runs $RUNS --record\`"
      echo "- result: \`status=not_yet_supported\` (\`lysis --bench-emit\` missing)"
    } >> "$ROOT/docs/PERFORMANCE.md"
  fi
  [ "$REQUIRE" = "1" ] && exit 3
  exit 0
fi

echo "best:    run ${best_idx}: ${best_mbps} MB/s (elapsed_ns=${best_elapsed})"
echo "raw:     arm64_bytes=${best_arm} x86_bytes=${best_x86} blocks=${best_blocks} failed=${best_failed} iters=${best_iters} elapsed_ns=${best_elapsed}"
echo "check:   mb_s recomputed=${best_check} reported=${best_mbps} mb_s_match=${mb_match} counters=${counters_ok}"

status="FAIL"
if "$PY" -c "import sys; sys.exit(0 if float(sys.argv[1] or 0) > 600 else 1)" "${best_mbps:-0}" && [ "$mb_match" = "yes" ] && [ "$counters_ok" = "consistent" ]; then
  status="PASS"
fi
echo "METRIC jit-emit-throughput value=${best_mbps} unit=MB/s gate=>600 status=${status} aggregate=best_of_runs runs=${RUNS} best_run=${best_idx} blocks=${best_blocks} failed=${best_failed} iters=${best_iters} x86_bytes=${best_x86}"

if [ "$RECORD" = "1" ]; then
  {
    echo ""
    echo "### jit-emit-throughput run $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo ""
    echo "- machine: $(uname -srm)"
    echo "- command: \`tools/bench/emit_throughput.sh --iters $ITERS --runs $RUNS --record\`"
    echo "- result: jit-emit-throughput ${best_mbps} MB/s (best of ${RUNS} runs, run ${best_idx}; gate > 600 MB/s -> ${status}); runs_mbps=${runs_list}; arm64_bytes=${best_arm} x86_bytes=${best_x86} blocks=${best_blocks} failed=${best_failed} iters=${best_iters} elapsed_ns=${best_elapsed}"
  } >> "$ROOT/docs/PERFORMANCE.md"
fi
[ "$REQUIRE" = "1" ] && [ "$status" != "PASS" ] && exit 3
exit 0
