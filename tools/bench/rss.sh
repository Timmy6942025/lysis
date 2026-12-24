#!/usr/bin/env bash
# Gate-1 translator RSS runner (specs/verification.md G1.4):
#   peak RSS (wait4 ru_maxrss; Linux VmHWM-equivalent) of the lysis process under
#   a workload minus a baseline invocation of the same binary.
# Workload preference:
#   1. `lysis run bench/out/fib.x86_64.elf`      (needs the `run` mode)
#   2. `lysis --bench-emit <corpus> --iters 1`   (needs the `--bench-emit` mode)
# Baseline is `lysis` with no arguments (startup only).
# Reports status=not_yet_supported cleanly when neither workload mode works.
#
# Usage: tools/bench/rss.sh [--lysis-bin PATH] [--require] [--record]
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../.." && pwd)"
PY="${PYTHON:-python3}"
LYSIS="${LYSIS_BIN:-$ROOT/lysis}"
OUT="${BENCH_OUT:-$ROOT/bench/out}"
CORPUS="${BENCH_CORPUS:-$ROOT/bench/corpus/blocks.bin}"
REQUIRE=0
RECORD=0

while [ $# -gt 0 ]; do
  case "$1" in
    --lysis-bin) LYSIS="$2"; shift 2 ;;
    --require) REQUIRE=1; shift ;;
    --record) RECORD=1; shift ;;
    -h|--help) sed -n '2,14p' "$0"; exit 0 ;;
    *) echo "rss.sh: unknown argument $1" >&2; exit 2 ;;
  esac
done

if [ ! -f "$CORPUS" ]; then
  "$PY" "$DIR/gen_corpus.py" --out "$CORPUS" --manifest "$(dirname "$CORPUS")/manifest.json" >/dev/null
fi

echo "== lysis Gate-1 translator RSS =="
echo "machine: $(uname -srm) | date: $(date -u +%Y-%m-%dT%H:%M:%SZ)"

if [ ! -x "$LYSIS" ]; then
  echo "METRIC translator-rss value=n/a unit=MiB gate=<16 status=not_yet_supported reason=lysis_binary_missing"
  [ "$REQUIRE" = "1" ] && exit 3
  exit 0
fi

jget() { printf '%s' "$1" | "$PY" -c 'import json,sys; print(json.load(sys.stdin)[sys.argv[1]])' "$2"; }

base_json="$("$PY" "$DIR/benchlib.py" rss -- "$LYSIS")"
base_bytes="$(jget "$base_json" ru_maxrss_bytes)"
base_mib="$(jget "$base_json" ru_maxrss_mib)"

workload=""
work_cmd=()
if [ -x "$OUT/fib.x86_64.elf" ] && printf 'fib(' | grep -q "$("$LYSIS" run "$OUT/fib.x86_64.elf" 2>/dev/null | head -c 4 || true)"; then
  workload="run fib.x86_64.elf"
  work_cmd=("$LYSIS" run "$OUT/fib.x86_64.elf")
elif "$LYSIS" --bench-emit "$CORPUS" --iters 1 2>/dev/null | grep -q 'emit_mbps='; then
  workload="--bench-emit corpus"
  work_cmd=("$LYSIS" --bench-emit "$CORPUS" --iters 1)
fi

if [ -z "$workload" ]; then
  echo "baseline ($LYSIS): ru_maxrss=${base_mib} MiB"
  echo "note: neither \`lysis run <elf>\` nor \`lysis --bench-emit\` works on the current binary"
  echo "METRIC translator-rss value=n/a unit=MiB gate=<16 status=not_yet_supported baseline_mib=${base_mib}"
  if [ "$RECORD" = "1" ]; then
    {
      echo ""
      echo "### translator-rss run $(date -u +%Y-%m-%dT%H:%M:%SZ)"
      echo ""
      echo "- machine: $(uname -srm)"
      echo "- command: \`tools/bench/rss.sh --record\`"
      echo "- baseline ru_maxrss: ${base_mib} MiB; result: \`status=not_yet_supported\` (no workload mode)"
    } >> "$ROOT/docs/PERFORMANCE.md"
  fi
  [ "$REQUIRE" = "1" ] && exit 3
  exit 0
fi

work_json="$("$PY" "$DIR/benchlib.py" rss -- "${work_cmd[@]}")"
work_bytes="$(jget "$work_json" ru_maxrss_bytes)"
work_mib="$(jget "$work_json" ru_maxrss_mib)"

read -r delta_mib delta_cm status <<EOF
$(printf '%s %s\n' "$work_bytes" "$base_bytes" | "$PY" -c '
import sys
w, b = map(int, sys.stdin.read().split())
cm = (w - b) * 100 / 1048576.0
mib = (w - b) / 1048576.0
status = "PASS" if (w - b) < 16 * 1048576 else "FAIL"
print(f"{mib:.3f} {cm:.2f} {status}")
')
EOF

echo "baseline ($LYSIS): ru_maxrss=${base_mib} MiB (${base_bytes} bytes)"
echo "workload ($workload): ru_maxrss=${work_mib} MiB (${work_bytes} bytes)"
echo "delta: ${delta_mib} MiB"
echo "METRIC translator-rss value=${delta_mib} unit=MiB gate=<16 status=${status} baseline_mib=${base_mib} workload_mib=${work_mib} workload='${workload}'"

if [ "$RECORD" = "1" ]; then
  {
    echo ""
    echo "### translator-rss run $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo ""
    echo "- machine: $(uname -srm)"
    echo "- command: \`tools/bench/rss.sh --record\`"
    echo "- baseline ru_maxrss=${base_mib} MiB; workload (${workload}) ru_maxrss=${work_mib} MiB; delta=${delta_mib} MiB; gate < 16 MiB -> ${status}"
  } >> "$ROOT/docs/PERFORMANCE.md"
fi
[ "$REQUIRE" = "1" ] && [ "$status" != "PASS" ] && exit 3
exit 0
