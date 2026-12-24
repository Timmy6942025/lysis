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
printf 'hello\nworld\n' > "$TMP/in2.txt"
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
run_case_in() {
  name="$1"; infile="$2"; bin="$3"; shift 3
  total=$((total + 1))
  out="$(timeout 10 "$LYSIS" run "$BIN/$bin" "$@" < "$infile" 2>/dev/null)"; rc=$?
  exp_out="$(cat "$EXP/$name.out")"; exp_rc="$(cat "$EXP/$name.rc")"
  if [ "$out" = "$exp_out" ] && [ "$rc" = "$exp_rc" ]; then
    echo "PASS $name (rc=$rc)"; pass=$((pass + 1))
  else
    echo "FAIL $name (rc=$rc expected $exp_rc)"; diff <(printf '%s\n' "$exp_out") <(printf '%s\n' "$out") | head -5
  fi
}
run_case_in wc_l "$TMP/in.txt" wc -l
run_case_in wc_w "$TMP/in.txt" wc -w
run_case_in wc_c "$TMP/in.txt" wc -c
run_case_in md5sum_stdin "$TMP/in.txt" md5sum
run_case_in sha256sum_stdin "$TMP/in.txt" sha256sum
run_case head_bytes head -c 5 "$TMP/in.txt"
run_case tail_bytes tail -c 6 "$TMP/in.txt"
run_case echo_two echo a b
run_case printf_multi printf '%s=%d;' a 1
run_case basename_root basename /
run_case dirname_root dirname /a
run_case_in tr_delete_l "$TMP/in.txt" tr -d l
run_case seq_single seq 4
run_case_in cat_stdin "$TMP/in.txt" cat
run_case_in wc_m "$TMP/in.txt" wc -m
run_case head_n_two head -n 2 "$TMP/in.txt"
run_case basename_trailing basename /a/b/
run_case dirname_root_slash dirname /
run_case seq_sep_slash seq -s/ 1 3
run_case_in tr_squeeze_l "$TMP/in.txt" tr -s l
run_case head_c0 head -c 0 "$TMP/in.txt"
run_case tail_c0 tail -c 0 "$TMP/in.txt"
run_case_in md5sum_b_stdin "$TMP/in.txt" md5sum -b
run_case cat_same_twice cat "$TMP/in.txt" "$TMP/in.txt"
run_case printf_two printf '%s=%d;' a 1
run_case printf_zero printf '%05d' 42
run_case echo_dashn_multi echo a b c
run_case uname_o uname -o
run_case basename_two basename /a/b/c
run_case echo_basic echo hello real
run_case echo_n echo -n hi
run_case printf_basic printf '%s %d\n' hello 42
run_case printf_hex printf '%04x\n' 255
run_case basename basename /a/b/c
run_case basename_suffix basename /a/b/c.txt .txt
run_case dirname dirname /a/b/c
run_case dirname_multi dirname /a/b/c /x/y
run_case head_first head -1 "$TMP/in.txt"
run_case head_two head -2 "$TMP/in.txt"
run_case tail_last tail -1 "$TMP/in.txt"
run_case tail_two tail -2 "$TMP/in.txt"
run_case cat_file cat "$TMP/in.txt"
run_case cat_two cat "$TMP/in.txt" "$TMP/in2.txt"
run_case_in tr_upper "$TMP/in.txt" tr a-z A-Z
run_case_in tr_delete "$TMP/in.txt" tr -d e
run_case seq_basic seq 1 5
run_case seq_sep seq -s, 1 3
run_case uname_s uname -s
run_case uname_r uname -r
run_case uname_m uname -m
run_case uname_a uname -a
run_case true true
run_case false false
run_case env_empty env -i
run_case tty_not tty
echo "realbin-pass: $pass/$total"
[ "$pass" = "$total" ]
