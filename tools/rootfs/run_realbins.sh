#!/bin/bash
# run_realbins.sh — Gate 2.1 check: run real third-party Linux x86-64 binaries from the
# Ubuntu rootfs under `lysis run` and compare stdout + exit code with expected outputs.
#   tools/rootfs/run_realbins.sh [path/to/lysis]
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOTFS="${ROOTFS:-$HOME/.capy/work/lysis-rootfs/ubuntu}"
LYSIS="${1:-$HERE/../../lysis}"
BIN="$ROOTFS/usr/bin"
EXP="$HERE/expected_realbins"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/lysis-realbin.XXXXXX")"
printf 'hello\nworld\n' > "$TMP/in.txt"
trap 'rm -rf "$TMP"' EXIT
pass=0; total=0
run_case() {
  name="$1"; bin="$2"; shift 2
  total=$((total + 1))
  out="$(timeout 10 "$LYSIS" run "$BIN/$bin" "$@" 2>/dev/null)"; rc=$?
  exp_out="$(cat "$EXP/$name.out")"; exp_rc="$(cat "$EXP/$name.rc")"
  if [ "$out" = "$exp_out" ] && [ "$rc" = "$exp_rc" ]; then
    echo "PASS $name (rc=$rc)"; pass=$((pass + 1))
  else
    echo "FAIL $name (rc=$rc expected $exp_rc)"; diff <(printf '%s\n' "$exp_out") <(printf '%s\n' "$out") | head -5
  fi
}
run_case echo_basic echo hello real
run_case printf_basic printf '%s %d\n' hello 42
run_case basename basename /a/b/c
run_case dirname dirname /a/b/c
run_case head_first head -1 "$TMP/in.txt"
run_case tail_last tail -1 "$TMP/in.txt"
run_case uname_s uname -s
run_case uname_a uname -a
run_case true true
run_case false false
echo "realbin-pass: $pass/$total"
[ "$pass" = "$total" ]
