#!/bin/bash
# mock_lysis.sh — stand-in for the `lysis` binary to dry-run the oracle/bench
# harnesses before the translator CLI exists.
#   run <elf> [args]          delegates to the qemu ELF oracle
#   --bench-emit <corpus>     accepts either the W1-18 block corpus file
#                             (bench/corpus/blocks.bin) or a directory of
#                             *.x86_64-linux.elf files, and prints the
#                             `lysis-bench-emit:` line with fabricated timing.
set -u
HERE="$(cd "$(dirname "$0")/.." && pwd)"          # tools
case "${1:-}" in
  run) shift; exec "$HERE/oracle/qemu_run.sh" "$@" ;;
  --bench-emit)
    shift
    corpus="${1:-}"; shift || true
    iters=8
    while [ $# -gt 0 ]; do
      case "$1" in --iters) iters="$2"; shift ;; esac
      shift
    done
    [ -n "$corpus" ] || { echo "mock_lysis: --bench-emit needs a corpus" >&2; exit 2; }
    python3 - "$corpus" "$iters" <<'PY'
import os, struct, sys
corpus, iters = sys.argv[1], max(1, int(sys.argv[2]))
if os.path.isdir(corpus):
    files = sorted(f for f in os.listdir(corpus) if f.endswith(".x86_64-linux.elf"))
    blob = b"".join(open(os.path.join(corpus, f), "rb").read() for f in files)
    count = len(files)
    x86 = len(blob)
else:
    raw = open(corpus, "rb").read()
    count = struct.unpack_from("<I", raw, 0)[0] if len(raw) >= 4 else 0
    off, x86, blocks = 4, 0, 0
    while off + 4 <= len(raw) and blocks < count:
        n = struct.unpack_from("<I", raw, off)[0]; off += 4
        if off + n > len(raw): break
        x86 += n; off += n; blocks += 1
    count = blocks
# fabricate: emit ~10x the x86 bytes at a "measured" 750 MB/s
arm = x86 * 10 * iters  # emit_bench accumulates across iters
elapsed_ns = max(1, int(arm / 750_000_000 * 1e9))
mbps = int(round(arm * 1000.0 / elapsed_ns))
print(f"lysis-bench-emit: arm64_bytes={arm} x86_bytes={x86} blocks={count} failed=0 "
      f"iters={iters} elapsed_ns={elapsed_ns} emit_mbps={mbps}")
PY
    ;;
  *) echo "mock_lysis: unknown command ${1:-}" >&2; exit 2 ;;
esac
