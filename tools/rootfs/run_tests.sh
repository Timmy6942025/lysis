#!/bin/bash
# run_tests.sh — Gate 2 check: run the dynamic glibc test binaries under `lysis run`
# and compare stdout + exit code with the qemu-system oracle captures in expected/.
#   tools/rootfs/run_tests.sh [path/to/lysis]
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
LYSIS="${1:-$ROOT/lysis}"
pass=0; total=0
for bin in "$HERE"/bin/*; do
  name="$(basename "$bin")"
  [ -f "$HERE/expected/$name.out" ] || continue
  total=$((total + 1))
  out="$("$LYSIS" run "$bin" 2>/dev/null)"; rc=$?
  exp_out="$(cat "$HERE/expected/$name.out")"
  exp_rc="$(cat "$HERE/expected/$name.rc")"
  if [ "$out" = "$exp_out" ] && [ "$rc" = "$exp_rc" ]; then
    echo "PASS $name (rc=$rc)"; pass=$((pass + 1))
  else
    echo "FAIL $name (rc=$rc expected $exp_rc)"
    diff <(printf '%s\n' "$exp_out") <(printf '%s\n' "$out") | head -10
  fi
done
echo "dynamic-elf-pass: $pass/$total"
[ "$pass" = "$total" ]
