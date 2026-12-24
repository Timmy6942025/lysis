#!/usr/bin/env bash
# Gate-1 emit-throughput runner (specs/verification.md G1.3):
#   decode+emit the block corpus N times; ARM64 bytes emitted per second.
#   Contract: `lysis --bench-emit <corpus> [--iters N]` prints one line containing
#     lysis-bench-emit: arm64_bytes=<n> x86_bytes=<n> blocks=<n> failed=<n> iters=<n> elapsed_ns=<n> emit_mbps=<n>
#   (format produced by lysis.bench.emit_bench.format_line).
# If that mode is missing the script reports status=not_yet_supported and exits 0
# (or 3 with --require).
#
# Usage: tools/bench/emit_throughput.sh [--iters N] [--corpus PATH] [--lysis-bin PATH]
#                                       [--cmd "override command"] [--require] [--record]
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../.." && pwd)"
PY="${PYTHON:-python3}"
LYSIS="${LYSIS_BIN:-$ROOT/lysis}"
OUT="${BENCH_OUT:-$ROOT/bench/out}"
CORPUS="${BENCH_CORPUS:-$ROOT/bench/corpus/blocks.bin}"
ITERS="${EMIT_ITERS:-8}"
CMD_OVERRIDE=""
REQUIRE=0
RECORD=0

while [ $# -gt 0 ]; do
  case "$1" in
    --iters) ITERS="$2"; shift 2 ;;
    --corpus) CORPUS="$2"; shift 2 ;;
    --lysis-bin) LYSIS="$2"; shift 2 ;;
    --cmd) CMD_OVERRIDE="$2"; shift 2 ;;
    --require) REQUIRE=1; shift ;;
    --record) RECORD=1; shift ;;
    -h|--help) sed -n '2,14p' "$0"; exit 0 ;;
    *) echo "emit_throughput.sh: unknown argument $1" >&2; exit 2 ;;
  esac
done

if [ ! -f "$CORPUS" ]; then
  echo "== corpus missing, generating =="
  BENCH_OUT="$OUT" "$PY" "$DIR/gen_corpus.py" --out "$CORPUS" --manifest "$(dirname "$CORPUS")/manifest.json" >/dev/null
fi

echo "== lysis Gate-1 emit throughput =="
echo "machine: $(uname -srm) | date: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
echo "corpus:  $CORPUS ($(wc -c < "$CORPUS" | tr -d ' ') bytes)"

if [ -n "$CMD_OVERRIDE" ]; then
  out="$(bash -c "$CMD_OVERRIDE" 2>/dev/null || true)"
elif [ -x "$LYSIS" ]; then
  echo "lysis:   $LYSIS"
  out="$("$LYSIS" --bench-emit "$CORPUS" --iters "$ITERS" 2>/dev/null || true)"
else
  out=""
fi

if ! printf '%s' "$out" | grep -q 'emit_mbps='; then
  echo "note: --bench-emit mode is not supported by the current lysis binary"
  echo "METRIC jit-emit-throughput value=n/a unit=MB/s gate=>600 status=not_yet_supported"
  if [ "$RECORD" = "1" ]; then
    {
      echo ""
      echo "### jit-emit-throughput run $(date -u +%Y-%m-%dT%H:%M:%SZ)"
      echo ""
      echo "- machine: $(uname -srm)"
      echo "- command: \`tools/bench/emit_throughput.sh --iters $ITERS --record\`"
      echo "- result: \`status=not_yet_supported\` (\`lysis --bench-emit\` missing)"
    } >> "$ROOT/docs/PERFORMANCE.md"
  fi
  [ "$REQUIRE" = "1" ] && exit 3
  exit 0
fi

line="$(printf '%s\n' "$out" | grep 'emit_mbps=' | tail -1)"
field() { printf '%s' "$line" | tr ' ' '\n' | grep "^$1=" | tail -1 | cut -d= -f2; }
arm_bytes="$(field arm64_bytes)"
x86_bytes="$(field x86_bytes)"
blocks="$(field blocks)"
failed="$(field failed)"
iters="$(field iters)"
elapsed_ns="$(field elapsed_ns)"
mbps="$(field emit_mbps)"
# Recompute MB/s independently from the raw counters.
check_mbps="$("$PY" "$DIR/benchlib.py" mbps --bytes "${arm_bytes:-0}" --ns "${elapsed_ns:-0}" | "$PY" -c 'import json,sys; print(json.load(sys.stdin)["mb_s"])')"

status="FAIL"
if "$PY" -c "import sys; sys.exit(0 if float(sys.argv[1] or 0) > 600 else 1)" "${mbps:-0}"; then status="PASS"; fi
echo "raw:     arm64_bytes=${arm_bytes} x86_bytes=${x86_bytes} blocks=${blocks} failed=${failed} iters=${iters} elapsed_ns=${elapsed_ns}"
echo "check:   mb_s recomputed=${check_mbps} reported=${mbps}"
echo "METRIC jit-emit-throughput value=${mbps} unit=MB/s gate=>600 status=${status} blocks=${blocks} failed=${failed} iters=${iters} x86_bytes=${x86_bytes}"

if [ "$RECORD" = "1" ]; then
  {
    echo ""
    echo "### jit-emit-throughput run $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo ""
    echo "- machine: $(uname -srm)"
    echo "- command: \`tools/bench/emit_throughput.sh --iters $ITERS --record\`"
    echo "- result: jit-emit-throughput ${mbps} MB/s (gate > 600 MB/s -> ${status}); arm64_bytes=${arm_bytes} x86_bytes=${x86_bytes} blocks=${blocks} failed=${failed} iters=${iters} elapsed_ns=${elapsed_ns}"
  } >> "$ROOT/docs/PERFORMANCE.md"
fi
[ "$REQUIRE" = "1" ] && [ "$status" != "PASS" ] && exit 3
exit 0
