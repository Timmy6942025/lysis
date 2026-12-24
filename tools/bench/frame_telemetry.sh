#!/usr/bin/env bash
# Gate-3 frame-time telemetry harness (placeholder until the runtime emits frames).
# Reads a CSV of per-frame durations in milliseconds (one number per line, or the
# first column of a CSV row) and reports fps / p50 / p95 / p99 / dropped frames.
# Without a CSV it emits the placeholder status and the expected input contract.
#
# Usage: tools/bench/frame_telemetry.sh [--csv FILE] [--budget-ms 16.667] [--synthetic N] [--record]
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../.." && pwd)"
PY="${PYTHON:-python3}"
CSV=""
BUDGET_MS="16.667"
SYNTHETIC=0
RECORD=0

while [ $# -gt 0 ]; do
  case "$1" in
    --csv) CSV="$2"; shift 2 ;;
    --budget-ms) BUDGET_MS="$2"; shift 2 ;;
    --synthetic) SYNTHETIC="$2"; shift 2 ;;
    --record) RECORD=1; shift ;;
    -h|--help) sed -n '2,8p' "$0"; exit 0 ;;
    *) echo "frame_telemetry.sh: unknown argument $1" >&2; exit 2 ;;
  esac
done

echo "== lysis Gate-3 frame-time telemetry (placeholder) =="
echo "machine: $(uname -srm) | date: $(date -u +%Y-%m-%dT%H:%M:%SZ)"

if [ -z "$CSV" ] && [ "$SYNTHETIC" = "0" ]; then
  cat <<'EOF'
contract: the runtime writes per-frame durations (ms) to a CSV, one per line, e.g.
  16.42
  16.71
  21.08
then:
  METRIC frame-p99 value=<ms> unit=ms gate=<33.3 status=<PASS|FAIL> dropped=<n>
status: awaiting runtime frame hooks (Gate 3)
METRIC frame-time value=n/a unit=ms gate=<33.3 status=placeholder
EOF
  exit 0
fi

args=(frames --budget-ms "$BUDGET_MS")
if [ "$SYNTHETIC" != "0" ]; then
  args+=(--synthetic "$SYNTHETIC")
else
  args+=(--csv "$CSV")
fi
json="$("$PY" "$DIR/benchlib.py" "${args[@]}")"
echo "raw: $json"
p99="$("$PY" -c 'import json,sys; print(json.loads(sys.argv[1]).get("p99_ms","n/a"))' "$json")"
status="$("$PY" -c 'import json,sys; d=json.loads(sys.argv[1]); print("n/a" if d.get("status")!="ok" else ("PASS" if d["p99_ms"] <= 33.3 else "FAIL"))' "$json")"
echo "METRIC frame-time value=${p99} unit=ms gate=<33.3 status=${status} json='${json}'"

if [ "$RECORD" = "1" ]; then
  {
    echo ""
    echo "### frame-time telemetry $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo ""
    echo "- machine: $(uname -srm)"
    echo "- command: \`tools/bench/frame_telemetry.sh ${CSV:+--csv $CSV}${SYNTHETIC:+--synthetic $SYNTHETIC} --record\`"
    echo "- result: p99=${p99} ms -> ${status}; json: ${json}"
  } >> "$ROOT/docs/PERFORMANCE.md"
fi
exit 0
