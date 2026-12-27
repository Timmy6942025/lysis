#!/usr/bin/env bash
# Self-test for the Gate-1 bench scripts: runs each runner against the current
# lysis binary (or a mock --cmd output) and asserts the METRIC / status lines.
# Exits 0 when every script honours the "not yet supported" contract or reports a
# valid metric; exits 1 on unexpected errors.
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../.." && pwd)"
PY="${PYTHON:-python3}"
fails=0
ok() { echo "  ok: $1"; }
bad() { echo "  FAIL: $1"; fails=$((fails + 1)); }

echo "== tools/bench selftest =="

echo "[1] build benchmarks"
if "$DIR/build.sh" >/dev/null; then ok "build.sh"; else bad "build.sh"; fi
for b in fib matmul sha256 zstd echo; do
  if [ -x "$ROOT/bench/out/$b.arm64" ] && [ -x "$ROOT/bench/out/$b.x86_64.elf" ]; then
    ok "built $b (arm64 + x86_64 ELF)"
  else
    bad "missing binary for $b"
  fi
done
if [ -f "$ROOT/bench/corpus/blocks.bin" ]; then ok "corpus present"; else
  "$PY" "$DIR/gen_corpus.py" --out "$ROOT/bench/corpus/blocks.bin" --manifest "$ROOT/bench/corpus/manifest.json" >/dev/null
  ok "corpus generated"
fi

echo "[2] run.sh against current lysis binary"
out="$("$DIR/run.sh" --reps 1 2>&1)"
if printf '%s' "$out" | grep -q '^METRIC native-speed '; then ok "run.sh emits METRIC line"; else bad "run.sh missing METRIC: $out"; fi
if printf '%s' "$out" | grep -qE 'status=(not_yet_supported|PASS|FAIL)'; then ok "run.sh emits status"; else bad "run.sh missing status"; fi
json="$("$PY" "$DIR/benchlib.py" time --reps 1 -- "$ROOT/bench/out/fib.arm64")"
if printf '%s' "$json" | grep -q 'stdout_sha256'; then ok "benchlib time reports stdout hash"; else bad "benchlib time broken"; fi

echo "[3] emit_throughput.sh (mock CLI output validates parsing + math)"
mock_line='lysis-bench-emit: arm64_bytes=600000000 x86_bytes=10000000 blocks=1024 failed=0 iters=1 elapsed_ns=1000000000 emit_mbps=600'
out="$("$DIR/emit_throughput.sh" --cmd "echo '$mock_line'")"
if printf '%s' "$out" | grep -q 'value=600'; then ok "emit_throughput parses mock metric"; else bad "emit_throughput mock parse failed: $out"; fi
if printf '%s' "$out" | grep -q 'recomputed=600'; then ok "emit_throughput recomputes MB/s"; else bad "emit_throughput recompute mismatch"; fi
tmpd="$(mktemp -d)"
printf '0' > "$tmpd/n"
seq_cmd="n=\$(cat '$tmpd/n'); n=\$((n+1)); echo \$n > '$tmpd/n'; case \$n in 1) echo 'lysis-bench-emit: arm64_bytes=500000000 x86_bytes=10000000 blocks=1024 failed=0 iters=1 elapsed_ns=1000000000 emit_mbps=500';; 2) echo 'lysis-bench-emit: arm64_bytes=700000000 x86_bytes=10000000 blocks=1024 failed=0 iters=1 elapsed_ns=1000000000 emit_mbps=700';; *) echo 'lysis-bench-emit: arm64_bytes=600000000 x86_bytes=10000000 blocks=1024 failed=0 iters=1 elapsed_ns=1000000000 emit_mbps=600';; esac"
out="$("$DIR/emit_throughput.sh" --runs 3 --cmd "$seq_cmd")"
if printf '%s' "$out" | grep -q 'value=700' && printf '%s' "$out" | grep -q 'runs=3' && printf '%s' "$out" | grep -q 'best_run=2' && printf '%s' "$out" | grep -q 'recomputed=700'; then ok "emit_throughput best-of-N picks max run"; else bad "emit_throughput best-of-N failed: $out"; fi
rm -rf "$tmpd"
out="$("$DIR/emit_throughput.sh" --cmd "echo 'lysis: demo output'")"
if printf '%s' "$out" | grep -q 'status=not_yet_supported'; then ok "emit_throughput cleanly reports missing mode"; else bad "emit_throughput missing-mode report failed: $out"; fi

echo "[4] rss.sh"
out="$("$DIR/rss.sh" 2>&1)"
if printf '%s' "$out" | grep -qE '^METRIC translator-rss .*status=(not_yet_supported|PASS|FAIL)'; then ok "rss.sh emits METRIC line"; else bad "rss.sh METRIC missing: $out"; fi

echo "[5] frame_telemetry.sh placeholder"
out="$("$DIR/frame_telemetry.sh" 2>&1)"
if printf '%s' "$out" | grep -q 'status=placeholder'; then ok "frame telemetry placeholder"; else bad "frame telemetry placeholder missing: $out"; fi
out="$("$DIR/frame_telemetry.sh" --synthetic 200 2>&1)"
if printf '%s' "$out" | grep -q 'METRIC frame-time'; then ok "frame telemetry synthetic stats"; else bad "frame telemetry stats failed: $out"; fi

if [ "$fails" = "0" ]; then
  echo "selftest: PASS"
  exit 0
fi
echo "selftest: FAIL ($fails)"
exit 1
